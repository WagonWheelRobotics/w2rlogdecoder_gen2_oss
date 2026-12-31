#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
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

// Fast O(N) overlapping Allan Deviation using cumulative integral (theta)
std::vector<double> computeOverlappingAdev(const std::vector<double>& x,
                                           double dt,
                                           const std::vector<int>& mList)
{
    const size_t n = x.size();
    std::vector<double> theta(n + 1, 0.0);
    for (size_t i = 0; i < n; ++i)
    {
        double v = std::isfinite(x[i]) ? x[i] : 0.0;
        theta[i + 1] = theta[i] + v * dt;
    }

    std::vector<double> adev(mList.size(), std::numeric_limits<double>::quiet_NaN());
    for (size_t k = 0; k < mList.size(); ++k)
    {
        size_t m = static_cast<size_t>(mList[k]);
        if (m == 0 || 2 * m >= n) continue;
        double tau = static_cast<double>(m) * dt;
        double sumSq = 0.0;
        size_t count = n - 2 * m;
        for (size_t i = 0; i < count; ++i)
        {
            double d = theta[i + 2 * m] - 2.0 * theta[i + m] + theta[i];
            sumSq += d * d;
        }
        double avar = sumSq / (2.0 * tau * tau * static_cast<double>(count));
        adev[k] = std::sqrt(std::max(0.0, avar));
    }
    return adev;
}

static const int kImuReqItems[] = {
    static_cast<int>(itemType::gyroXD),
    static_cast<int>(itemType::gyroYD),
    static_cast<int>(itemType::gyroZD),
    static_cast<int>(itemType::accXG),
    static_cast<int>(itemType::accYG),
    static_cast<int>(itemType::accZG)
};

class imuAllanPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "IMU Allan Standard Deviation"; }
    const char* description() const override
    {
        return "Compute Overlapping Allan Variance/Deviation for 6-axis IMU. Outputs _avar.json and _avar.w2.";
    }

    size_t inputSlotCount() const override { return 1; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        (void)index;
        pluginInputSlot slot{};
        slot.slotName = "imu0";
        slot.required = true;
        slot.requiredItems = kImuReqItems;
        slot.requiredItemCount = sizeof(kImuReqItems) / sizeof(kImuReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"numPoints\": 60,\n"
               "  \"maxTauSec\": 0.0,\n"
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

        int numPts = std::max(10, std::min(500, params.value("numPoints", 60)));
        double maxTauParam = params.value("maxTauSec", 0.0);
        bool genPlot = params.value("generatePlot", true);

        size_t n = ctx->getSlotSampleCount("imu0");
        if (n < 100)
        {
            ctx->log(2, "Need at least 100 IMU samples for Allan variance.");
            return -1;
        }

        std::vector<double> t(n), gx(n), gy(n), gz(n), ax(n), ay(n), az(n);
        size_t cnt = 0;
        ctx->getSlotTime("imu0", t.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroXD), gx.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroYD), gy.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::gyroZD), gz.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accXG),  ax.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accYG),  ay.data(), n, &cnt);
        ctx->getSlotColumn("imu0", static_cast<int>(itemType::accZG),  az.data(), n, &cnt);

        double dt = (t.back() > t.front()) ? ((t.back() - t.front()) / static_cast<double>(n - 1)) : 0.01;
        if (dt <= 0.0) dt = 0.01;
        double fsHz = std::round(1.0 / dt);
        if (fsHz < 1.0) fsHz = 1.0 / dt;
        dt = 1.0 / fsHz;

        int maxM = static_cast<int>(n / 9);
        if (maxTauParam > 0.0)
        {
            maxM = std::min(maxM, std::max(1, static_cast<int>(std::floor(maxTauParam / dt))));
        }
        if (maxM < 2)
        {
            ctx->log(2, "Data duration too short for Allan variance.");
            return -1;
        }

        // Build deduplicated log-spaced cluster sizes m
        std::vector<int> mList;
        double logMax = std::log10(static_cast<double>(maxM));
        for (int i = 0; i < numPts; ++i)
        {
            double frac = (numPts > 1) ? (static_cast<double>(i) / (numPts - 1)) : 0.0;
            int m = static_cast<int>(std::round(std::pow(10.0, frac * logMax)));
            if (m < 1) m = 1;
            if (mList.empty() || mList.back() != m)
            {
                mList.push_back(m);
            }
        }

        std::vector<double> taus;
        taus.reserve(mList.size());
        for (int m : mList) taus.push_back(static_cast<double>(m) * dt);

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        char infoBuf[160];
        std::snprintf(infoBuf, sizeof(infoBuf),
                      "imuAllan: N=%zu, fs=%.2f Hz, duration=%.1f s, %zu tau points (%.4f..%.2f s)",
                      n, fsHz, static_cast<double>(n) * dt, taus.size(), taus.front(), taus.back());
        emitLog(infoBuf);

        ctx->reportProgress(10, 100);
        auto agx = computeOverlappingAdev(gx, dt, mList);
        ctx->reportProgress(25, 100);
        auto agy = computeOverlappingAdev(gy, dt, mList);
        ctx->reportProgress(40, 100);
        auto agz = computeOverlappingAdev(gz, dt, mList);
        ctx->reportProgress(55, 100);
        auto aax = computeOverlappingAdev(ax, dt, mList);
        ctx->reportProgress(70, 100);
        auto aay = computeOverlappingAdev(ay, dt, mList);
        ctx->reportProgress(85, 100);
        auto aaz = computeOverlappingAdev(az, dt, mList);

        // Write legacy-compatible Allan variance JSON (<stem>_avar.json)
        fs::path srcPath(ctx->getSlotFilePath("imu0"));
        fs::path outJson = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_avar.json"));
        {
            json root;
            root["rate"] = fsHz;
            json dataArr = json::array();
            for (size_t i = 0; i < taus.size(); ++i)
            {
                if (!std::isfinite(agx[i]) || !std::isfinite(agy[i]) || !std::isfinite(agz[i]) ||
                    !std::isfinite(aax[i]) || !std::isfinite(aay[i]) || !std::isfinite(aaz[i]))
                {
                    continue;
                }
                // Store Allan variance (sigma^2) in SI units (rad/s)^2 and (m/s^2)^2 matching legacy taskImuAllan
                double vgx = (agx[i] * w2post::kDeg2Rad);
                double vgy = (agy[i] * w2post::kDeg2Rad);
                double vgz = (agz[i] * w2post::kDeg2Rad);
                double vax = (aax[i] * w2post::kOneG);
                double vay = (aay[i] * w2post::kOneG);
                double vaz = (aaz[i] * w2post::kOneG);

                json item;
                item["tau"] = taus[i];
                item["t"] = std::floor(taus[i] * fsHz) / fsHz;
                item["avar"] = {vgx * vgx, vgy * vgy, vgz * vgz, vax * vax, vay * vay, vaz * vaz};
                dataArr.push_back(std::move(item));
            }
            root["data"] = std::move(dataArr);

            std::ofstream jfs(outJson);
            if (jfs.is_open())
            {
                jfs << root.dump(2) << "\n";
                jfs.close();
                emitLog("JSON file is written to: " + outJson.string());
            }
        }

        // Write .w2 log/notes file (<stem>_avar.w2) matching legacy taskImuAllan and auto-load into tree
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_avar.w2"));
        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            std::string notes = "IMU Allan Variance\nSource: " + std::string(ctx->getSlotFilePath("imu0")) +
                                "\nJSON: " + outJson.string() + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote Allan variance W2: " + outW2.string()).c_str());
            ctx->addOutputFile(outW2.string().c_str());
        }
        else
        {
            ctx->log(2, ("Failed to create output W2 file: " + outW2.string()).c_str());
            return -1;
        }

        if (genPlot)
        {
            // Log10-Log10 Allan deviation plots
            auto toLog10 = [](const std::vector<double>& v)
            {
                std::vector<double> out;
                out.reserve(v.size());
                for (double x : v)
                {
                    out.push_back((std::isfinite(x) && x > 0.0) ? std::log10(x) : std::numeric_limits<double>::quiet_NaN());
                }
                return out;
            };
            auto logTau = toLog10(taus);

            json pGyro;
            pGyro["title"] = "imuAllan: Gyro ADEV log10(deg/s) vs log10(tau)";
            pGyro["timeDomain"] = "LOG10_TAU";
            pGyro["series"] = {
                {{"label", "log10(ADEV_gx)"}, {"x", logTau}, {"y", toLog10(agx)}},
                {{"label", "log10(ADEV_gy)"}, {"x", logTau}, {"y", toLog10(agy)}},
                {{"label", "log10(ADEV_gz)"}, {"x", logTau}, {"y", toLog10(agz)}}
            };
            ctx->addPlot(pGyro.dump().c_str());

            json pAcc;
            pAcc["title"] = "imuAllan: Accel ADEV log10(G) vs log10(tau)";
            pAcc["timeDomain"] = "LOG10_TAU";
            pAcc["series"] = {
                {{"label", "log10(ADEV_ax)"}, {"x", logTau}, {"y", toLog10(aax)}},
                {{"label", "log10(ADEV_ay)"}, {"x", logTau}, {"y", toLog10(aay)}},
                {{"label", "log10(ADEV_az)"}, {"x", logTau}, {"y", toLog10(aaz)}}
            };
            ctx->addPlot(pAcc.dump().c_str());
        }

        ctx->reportProgress(100, 100);
        return 0;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion() { return LOGDECODER_PLUGIN_API_VERSION; }
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new imuAllanPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
