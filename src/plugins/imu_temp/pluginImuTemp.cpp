#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "pluginApi.h"
#include "schema/itemTypes.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{

class firFilter
{
public:
    explicit firFilter(const std::vector<double>& coeffs)
        : coeffs_(coeffs)
    {
        double sum = 0.0;
        for (double c : coeffs_) sum += c;
        gain_ = (sum != 0.0) ? (1.0 / sum) : 1.0;
    }

    static std::vector<double> lowpass(int n, double f)
    {
        if ((n & 1) == 0) ++n;
        if (f <= 0.0 || f >= 0.5) return {};
        std::vector<double> c(static_cast<size_t>(n), 0.0);
        int w = n / 2;
        for (int i = -w; i <= w; ++i)
        {
            if (i == 0)
            {
                c[static_cast<size_t>(w)] = 2.0 * f;
            }
            else
            {
                c[static_cast<size_t>(i + w)] = std::sin(2.0 * M_PI * f * i) / (i * M_PI);
            }
        }
        return c;
    }

    bool filter(const std::vector<double>& in, std::vector<double>& out) const
    {
        int np = static_cast<int>(in.size());
        int nc = static_cast<int>(coeffs_.size());
        int w = nc / 2;
        if (w <= 0 || np <= 2) return false;

        out.resize(in.size());
        for (int p = 0; p < np; ++p)
        {
            double acc = 0.0;
            for (int q = 0; q < nc; ++q)
            {
                int idx = p - w + q;
                if (idx < 0) idx = 0;
                else if (idx >= np) idx = np - 1;
                acc += in[static_cast<size_t>(idx)] * coeffs_[static_cast<size_t>(q)];
            }
            out[static_cast<size_t>(p)] = gain_ * acc;
        }
        return true;
    }

private:
    std::vector<double> coeffs_;
    double gain_;
};

struct tempBin
{
    double tc = 0.0;
    double t0 = 0.0;
    double t1 = 0.0;
    double data[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    double sumWeight = 0.0;
    size_t count = 0;
};

static const int kImuTempReqItems[] = {
    static_cast<int>(itemType::gyroXD),
    static_cast<int>(itemType::gyroYD),
    static_cast<int>(itemType::gyroZD),
    static_cast<int>(itemType::accXG),
    static_cast<int>(itemType::accYG),
    static_cast<int>(itemType::accZG),
    static_cast<int>(itemType::temp)
};

class imuTempPlugin : public taskPluginBase
{
public:
    const char* name() const override
    {
        return "IMU Temp Calibration";
    }

    const char* description() const override
    {
        return "Compute IMU temperature bias calibration table (FIR low-pass + weighted temperature bins).";
    }

    size_t inputSlotCount() const override
    {
        return 4;
    }

    pluginInputSlot inputSlot(size_t index) const override
    {
        static const char* names[4] = {"imu0", "imu1", "imu2", "imu3"};
        pluginInputSlot slot{};
        slot.slotName = (index < 4) ? names[index] : "imu0";
        slot.required = (index == 0);
        slot.requiredItems = kImuTempReqItems;
        slot.requiredItemCount = sizeof(kImuTempReqItems) / sizeof(kImuTempReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"tempMin\": 10,\n"
               "  \"tempMax\": 50,\n"
               "  \"tempStep\": 5,\n"
               "  \"overlap\": 2,\n"
               "  \"acelRefTemp\": 25,\n"
               "  \"cutoffHz\": 1.0,\n"
               "  \"autoRange\": true,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx) return -1;

        json params = json::object();
        if (paramsJson && paramsJson[0] != '\0')
        {
            try { params = json::parse(paramsJson, nullptr, true, true); }
            catch (...) {}
        }

        int pTempMin = params.value("tempMin", 10);
        int pTempMax = params.value("tempMax", 50);
        int pTempStep = std::max(1, params.value("tempStep", 5));
        int pOverlap = std::max(0, params.value("overlap", 2));
        int pAcelRef = params.value("acelRefTemp", 25);
        double pCutoffHz = params.value("cutoffHz", 1.0);
        bool pAutoRange = params.value("autoRange", true);
        bool pGenPlot = params.value("generatePlot", true);

        const char* slotNames[4] = {"imu0", "imu1", "imu2", "imu3"};
        int processed = 0;

        for (int idx = 0; idx < 4; ++idx)
        {
            if (ctx->isCancelled()) return -2;
            const char* slot = slotNames[idx];
            if (!ctx->hasSlot(slot)) continue;

            size_t n = ctx->getSlotSampleCount(slot);
            if (n < 100)
            {
                ctx->log(1, (std::string(slot) + ": fewer than 100 IMU frames, skipping.").c_str());
                continue;
            }

            std::vector<double> t(n), gx(n), gy(n), gz(n), ax(n), ay(n), az(n), temp(n);
            size_t cnt = 0;
            ctx->getSlotTime(slot, t.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::gyroXD), gx.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::gyroYD), gy.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::gyroZD), gz.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::accXG),  ax.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::accYG),  ay.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::accZG),  az.data(), n, &cnt);
            ctx->getSlotColumn(slot, static_cast<int>(itemType::temp),   temp.data(), n, &cnt);

            // Estimate sampling rate
            double dt = (n > 1 && t.back() > t.front()) ? ((t.back() - t.front()) / static_cast<double>(n - 1)) : 0.01;
            double fsHz = std::max(2.0, std::round(1.0 / std::max(1e-6, dt)));

            // Apply FIR low-pass filter to temperature
            auto coeffs = firFilter::lowpass(101, std::min(0.45, pCutoffHz / fsHz));
            if (!coeffs.empty())
            {
                firFilter lp(coeffs);
                std::vector<double> tempLp;
                if (lp.filter(temp, tempLp))
                {
                    temp.swap(tempLp);
                }
            }

            auto mm = std::minmax_element(temp.begin(), temp.end());
            double minT = *mm.first;
            double maxT = *mm.second;

            int t0 = pAutoRange ? static_cast<int>(std::ceil(minT / pTempStep)) * pTempStep : pTempMin;
            int t1 = pAutoRange ? static_cast<int>(std::floor(maxT / pTempStep)) * pTempStep : pTempMax;
            if (t1 < t0)
            {
                ctx->log(2, (std::string(slot) + ": insufficient temperature range.").c_str());
                continue;
            }

            int nIndex = 1 + (t1 - t0) / pTempStep;
            double ovr = static_cast<double>(pTempStep + pOverlap);
            std::vector<tempBin> bins(static_cast<size_t>(nIndex));
            for (int b = 0; b < nIndex; ++b)
            {
                bins[static_cast<size_t>(b)].tc = static_cast<double>(t0 + b * pTempStep);
                bins[static_cast<size_t>(b)].t0 = bins[static_cast<size_t>(b)].tc - ovr;
                bins[static_cast<size_t>(b)].t1 = bins[static_cast<size_t>(b)].tc + ovr;
            }

            for (size_t i = 0; i < n; ++i)
            {
                if ((i & 0x3fff) == 0)
                {
                    if (ctx->isCancelled()) return -2;
                    ctx->reportProgress(static_cast<int64_t>(i), static_cast<int64_t>(n));
                }
                double ft = temp[i];
                int centerIdx = static_cast<int>((ft - t0) / pTempStep);
                for (int k = centerIdx - 2; k <= centerIdx + 2; ++k)
                {
                    if (k < 0 || k >= nIndex) continue;
                    auto& bin = bins[static_cast<size_t>(k)];
                    if (ft >= bin.t0 && ft <= bin.t1)
                    {
                        double w = 1.0 - std::fabs(ft - bin.tc) / (bin.t1 - bin.t0);
                        w *= w;
                        bin.sumWeight += w;
                        bin.data[0] += gx[i] * w;
                        bin.data[1] += gy[i] * w;
                        bin.data[2] += gz[i] * w;
                        bin.data[3] += ax[i] * w;
                        bin.data[4] += ay[i] * w;
                        bin.data[5] += az[i] * w;
                        bin.count++;
                    }
                }
            }

            bool allValid = true;
            for (auto& bin : bins)
            {
                if (bin.count == 0 || bin.sumWeight <= 0.0)
                {
                    ctx->log(2, ("No data found for temperature bin " + std::to_string(static_cast<int>(bin.tc)) + " degC").c_str());
                    allValid = false;
                    break;
                }
                for (int a = 0; a < 6; ++a)
                {
                    bin.data[a] /= bin.sumWeight;
                }
            }
            if (!allValid) continue;

            // Subtract accelerometer reference temperature offset
            int refIdx = std::max(0, std::min(nIndex - 1, (pAcelRef - t0) / pTempStep));
            double acelRef[3] = {
                bins[static_cast<size_t>(refIdx)].data[3],
                bins[static_cast<size_t>(refIdx)].data[4],
                bins[static_cast<size_t>(refIdx)].data[5]
            };
            for (auto& bin : bins)
            {
                for (int a = 0; a < 3; ++a)
                {
                    bin.data[3 + a] -= acelRef[a];
                }
            }

            // Write output JSON
            json outJson;
            json flatTable = json::array();
            for (const auto& bin : bins)
            {
                flatTable.push_back(bin.tc);
                for (int a = 0; a < 6; ++a)
                {
                    flatTable.push_back(bin.data[a]);
                }
            }
            outJson["imuTempCalib"] = flatTable;
            outJson["imuTempAxis"] = 6;
            outJson["imuTempNumIndex"] = nIndex;

            fs::path srcPath(ctx->getSlotFilePath(slot));
            fs::path outPath = srcPath.parent_path() / (srcPath.stem().string() + "_" + std::to_string(idx) + "_ttable.json");
            std::ofstream ofs(outPath);
            if (ofs.is_open())
            {
                ofs << outJson.dump(2) << "\n";
                ofs.close();
                ctx->log(0, ("Wrote temperature calibration table: " + outPath.string()).c_str());
                ctx->addOutputFile(outPath.string().c_str());
            }

            if (pGenPlot)
            {
                std::vector<double> tx, bgx, bgy, bgz;
                for (const auto& bin : bins)
                {
                    tx.push_back(bin.tc);
                    bgx.push_back(bin.data[0]);
                    bgy.push_back(bin.data[1]);
                    bgz.push_back(bin.data[2]);
                }
                json plotSpec;
                plotSpec["title"] = std::string("Gyro Temp Table #") + std::to_string(idx);
                plotSpec["timeDomain"] = "TEMP_C";
                plotSpec["series"] = {
                    {{"label", "gyro_x [deg/s]"}, {"x", tx}, {"y", bgx}},
                    {{"label", "gyro_y [deg/s]"}, {"x", tx}, {"y", bgy}},
                    {{"label", "gyro_z [deg/s]"}, {"x", tx}, {"y", bgz}}
                };
                ctx->addPlot(plotSpec.dump().c_str());
            }

            ++processed;
        }

        ctx->reportProgress(100, 100);
        return (processed > 0) ? 0 : 1;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion()
    {
        return LOGDECODER_PLUGIN_API_VERSION;
    }

    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin()
    {
        return new imuTempPlugin();
    }

    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin)
    {
        delete plugin;
    }
}
