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
#include "../common/w2PacketWriter.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{

struct tempTableRow
{
    double temp = 0.0;
    double bias[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
};

bool loadTempCalibJson(const std::string& path, std::vector<tempTableRow>& table)
{
    table.clear();
    if (path.empty()) return false;
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    try
    {
        json j = json::parse(ifs, nullptr, true, true);
        if (!j.contains("imuTempCalib") || !j["imuTempCalib"].is_array()) return false;
        const auto& arr = j["imuTempCalib"];
        int axis = j.value("imuTempAxis", 6);
        int stride = axis + 1;
        if (axis < 6 || arr.size() < static_cast<size_t>(stride * 2)) return false;
        size_t nRows = arr.size() / static_cast<size_t>(stride);
        table.resize(nRows);
        for (size_t r = 0; r < nRows; ++r)
        {
            table[r].temp = arr[r * stride].get<double>();
            for (int a = 0; a < 6; ++a)
            {
                table[r].bias[a] = arr[r * stride + 1 + a].get<double>();
            }
        }
        return table.size() >= 2;
    }
    catch (...)
    {
        return false;
    }
}

void applyTempBias(const std::vector<tempTableRow>& table, double temp, double imu[6])
{
    if (table.size() < 2) return;
    size_t idx0 = 0;
    if (temp <= table.front().temp)
    {
        idx0 = 0;
    }
    else if (temp >= table.back().temp)
    {
        idx0 = table.size() - 2;
    }
    else
    {
        for (size_t i = 0; i + 1 < table.size(); ++i)
        {
            if (temp >= table[i].temp && temp <= table[i + 1].temp)
            {
                idx0 = i;
                break;
            }
        }
    }
    const auto& p0 = table[idx0];
    const auto& p1 = table[idx0 + 1];
    double dt = p1.temp - p0.temp;
    double alpha = (std::fabs(dt) > 1e-9) ? ((temp - p0.temp) / dt) : 0.0;
    for (int a = 0; a < 6; ++a)
    {
        double bias = p0.bias[a] * (1.0 - alpha) + p1.bias[a] * alpha;
        imu[a] -= bias;
    }
}

struct scaleCalibData
{
    bool valid = false;
    double mGyro[16] = {};
    double mAcel[16] = {};
    double dcm[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};

bool loadScaleCalibJson(const std::string& path, scaleCalibData& out)
{
    out = scaleCalibData{};
    if (path.empty()) return false;
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    try
    {
        json j = json::parse(ifs, nullptr, true, true);
        if (!j.contains("imuScaleCalib") || !j["imuScaleCalib"].is_array() || j["imuScaleCalib"].size() < 32)
        {
            return false;
        }
        for (int i = 0; i < 16; ++i)
        {
            out.mGyro[i] = j["imuScaleCalib"][static_cast<size_t>(i)].get<double>();
            out.mAcel[i] = j["imuScaleCalib"][static_cast<size_t>(i + 16)].get<double>();
        }
        if (j.contains("imu2body") && j["imu2body"].is_array() && j["imu2body"].size() >= 9)
        {
            for (int i = 0; i < 9; ++i)
            {
                out.dcm[i] = j["imu2body"][static_cast<size_t>(i)].get<double>();
            }
        }
        out.valid = true;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void applyScaleCalib(const scaleCalibData& sc, bool applyDcm, double imu[6])
{
    if (!sc.valid) return;
    double g[3] = {
        sc.mGyro[0] * imu[0] + sc.mGyro[1] * imu[1] + sc.mGyro[2] * imu[2] + sc.mGyro[3],
        sc.mGyro[4] * imu[0] + sc.mGyro[5] * imu[1] + sc.mGyro[6] * imu[2] + sc.mGyro[7],
        sc.mGyro[8] * imu[0] + sc.mGyro[9] * imu[1] + sc.mGyro[10] * imu[2] + sc.mGyro[11]
    };
    double a[3] = {
        sc.mAcel[0] * imu[3] + sc.mAcel[1] * imu[4] + sc.mAcel[2] * imu[5] + sc.mAcel[3],
        sc.mAcel[4] * imu[3] + sc.mAcel[5] * imu[4] + sc.mAcel[6] * imu[5] + sc.mAcel[7],
        sc.mAcel[8] * imu[3] + sc.mAcel[9] * imu[4] + sc.mAcel[10] * imu[5] + sc.mAcel[11]
    };
    if (applyDcm)
    {
        for (int r = 0; r < 3; ++r)
        {
            imu[r]     = sc.dcm[r * 3 + 0] * g[0] + sc.dcm[r * 3 + 1] * g[1] + sc.dcm[r * 3 + 2] * g[2];
            imu[r + 3] = sc.dcm[r * 3 + 0] * a[0] + sc.dcm[r * 3 + 1] * a[1] + sc.dcm[r * 3 + 2] * a[2];
        }
    }
    else
    {
        for (int r = 0; r < 3; ++r)
        {
            imu[r] = g[r];
            imu[r + 3] = a[r];
        }
    }
}

static const int kImuCorReqItems[] = {
    static_cast<int>(itemType::gyroXD),
    static_cast<int>(itemType::gyroYD),
    static_cast<int>(itemType::gyroZD),
    static_cast<int>(itemType::accXG),
    static_cast<int>(itemType::accYG),
    static_cast<int>(itemType::accZG)
};

class imuCorPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "IMU Correct"; }
    const char* description() const override
    {
        return "Apply temperature calibration JSON and/or scale/alignment calibration JSON to IMU data. Outputs .w2 binary packets.";
    }

    size_t inputSlotCount() const override { return 1; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        (void)index;
        pluginInputSlot slot{};
        slot.slotName = "imu0";
        slot.required = true;
        slot.requiredItems = kImuCorReqItems;
        slot.requiredItemCount = sizeof(kImuCorReqItems) / sizeof(kImuCorReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"tempCalibJson\": \"\",\n"
               "  \"scaleCalibJson\": \"\",\n"
               "  \"applyDcm\": true,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx || !ctx->hasSlot("imu0")) return -1;

        json params = json::object();
        if (paramsJson && paramsJson[0] != '\0')
        {
            try { params = json::parse(paramsJson, nullptr, true, true); }
            catch (...) {}
        }

        std::string tempJsonPath = params.value("tempCalibJson", "");
        std::string scaleJsonPath = params.value("scaleCalibJson", "");
        bool applyDcm = params.value("applyDcm", true);
        bool genPlot = params.value("generatePlot", true);

        std::vector<tempTableRow> tempTable;
        scaleCalibData scaleCalib;
        bool hasTempCal = loadTempCalibJson(tempJsonPath, tempTable);
        bool hasScaleCal = loadScaleCalibJson(scaleJsonPath, scaleCalib);

        if (!hasTempCal && !hasScaleCal)
        {
            ctx->log(2, "Specify at least one valid tempCalibJson or scaleCalibJson file.");
            return -1;
        }

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        if (hasTempCal) emitLog("Loaded temp calib table (" + std::to_string(tempTable.size()) + " bins): " + tempJsonPath);
        if (hasScaleCal) emitLog("Loaded scale/alignment calibration matrix: " + scaleJsonPath);

        size_t n = ctx->getSlotSampleCount("imu0");
        if (n == 0) return -1;

        std::vector<double> t(n), localT(n, 0.0), gx(n), gy(n), gz(n), ax(n), ay(n), az(n), temp(n, 0.0);
        size_t cnt = 0;
        ctx->getSlotTime("imu0", t.data(), n, &cnt);
        bool hasLocalCol = ctx->getSlotColumn("imu0", static_cast<int>(itemType::local1), localT.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroXD), gx.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroYD), gy.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroZD), gz.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accXG),  ax.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accYG),  ay.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accZG),  az.data(), n, &cnt);
        bool hasTempCol = ctx->getSlotColumn("imu0", static_cast<int>(itemType::temp), temp.data(), n, &cnt);

        std::vector<double> cgx(n), cgy(n), cgz(n), cax(n), cay(n), caz(n);
        for (size_t i = 0; i < n; ++i)
        {
            if ((i & 0x3fff) == 0)
            {
                if (ctx->isCancelled()) return -2;
                ctx->reportProgress(static_cast<int64_t>(i), static_cast<int64_t>(n));
            }
            double imu[6] = {gx[i], gy[i], gz[i], ax[i], ay[i], az[i]};
            if (hasTempCal && hasTempCol)
            {
                applyTempBias(tempTable, temp[i], imu);
            }
            if (hasScaleCal)
            {
                applyScaleCalib(scaleCalib, applyDcm, imu);
            }
            cgx[i] = imu[0]; cgy[i] = imu[1]; cgz[i] = imu[2];
            cax[i] = imu[3]; cay[i] = imu[4]; caz[i] = imu[5];
        }

        uint32_t flags = w2post::kW2ImuFlagHasGlobal;
        if (hasLocalCol) flags |= w2post::kW2ImuFlagHasLocal;
        if (hasTempCol)  flags |= w2post::kW2ImuFlagHasTemp;

        fs::path srcPath(ctx->getSlotFilePath("imu0"));
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_cor.w2"));

        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            for (size_t i = 0; i < n; ++i)
            {
                w2post::w2ImuPacket pkt{};
                pkt.global = t[i];
                pkt.local = hasLocalCol ? localT[i] : 0.0;
                pkt.temp[0] = hasTempCol ? static_cast<float>(temp[i]) : 0.0f;
                pkt.temp[1] = pkt.temp[0];
                pkt.gyro[0] = cgx[i]; // deg/s (matches W2R-POST-CORIMUR0)
                pkt.gyro[1] = cgy[i];
                pkt.gyro[2] = cgz[i];
                pkt.acel[0] = cax[i]; // G (matches W2R-POST-CORIMUR0)
                pkt.acel[1] = cay[i];
                pkt.acel[2] = caz[i];
                pkt.flags = flags;
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdCorImuRate);
            }

            emitLog("Corrected " + std::to_string(n) + " IMU frames.");
            std::string notes = "IMU correction\nSource: " + std::string(ctx->getSlotFilePath("imu0")) + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote corrected IMU W2: " + outW2.string()).c_str());
            ctx->addOutputFile(outW2.string().c_str());
        }
        else
        {
            ctx->log(2, ("Failed to create output W2 file: " + outW2.string()).c_str());
            return -1;
        }

        if (genPlot)
        {
            json pGyro;
            pGyro["title"] = "imuCor: Corrected Gyro [deg/s]";
            pGyro["timeDomain"] = "GPS";
            pGyro["series"] = {
                {{"label", "cor_gx [deg/s]"}, {"x", t}, {"y", cgx}},
                {{"label", "cor_gy [deg/s]"}, {"x", t}, {"y", cgy}},
                {{"label", "cor_gz [deg/s]"}, {"x", t}, {"y", cgz}}
            };
            ctx->addPlot(pGyro.dump().c_str());
        }

        ctx->reportProgress(100, 100);
        return 0;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion() { return LOGDECODER_PLUGIN_API_VERSION; }
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new imuCorPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
