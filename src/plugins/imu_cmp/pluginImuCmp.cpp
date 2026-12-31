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

struct axisStats
{
    double mean = 0.0;
    double rms = 0.0;
    double maxAbs = 0.0;
};

axisStats computeStats(const std::vector<double>& v)
{
    axisStats st;
    if (v.empty()) return st;
    double sum = 0.0, sumSq = 0.0, mx = 0.0;
    for (double x : v)
    {
        sum += x;
        sumSq += x * x;
        mx = std::max(mx, std::fabs(x));
    }
    double n = static_cast<double>(v.size());
    st.mean = sum / n;
    st.rms = std::sqrt(sumSq / n);
    st.maxAbs = mx;
    return st;
}

static const int kImuReqItems[] = {
    static_cast<int>(itemType::gyroXD),
    static_cast<int>(itemType::gyroYD),
    static_cast<int>(itemType::gyroZD),
    static_cast<int>(itemType::accXG),
    static_cast<int>(itemType::accYG),
    static_cast<int>(itemType::accZG)
};

class imuCmpPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "IMU Compare"; }
    const char* description() const override
    {
        return "Compare two 6-axis IMU streams (gyro [deg/s] and accel [G]) over a selected time range. Outputs .w2 binary packets.";
    }

    size_t inputSlotCount() const override { return 2; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        static const char* names[2] = {"imuRef", "imuTarget"};
        pluginInputSlot slot{};
        slot.slotName = (index < 2) ? names[index] : "imuRef";
        slot.required = true;
        slot.requiredItems = kImuReqItems;
        slot.requiredItemCount = sizeof(kImuReqItems) / sizeof(kImuReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"useTimeRange\": false,\n"
               "  \"timeStart\": 0.0,\n"
               "  \"timeEnd\": 0.0,\n"
               "  \"timeOffsetTarget\": 0.0,\n"
               "  \"maxTimeDiffSec\": 0.05,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx || !ctx->hasSlot("imuRef") || !ctx->hasSlot("imuTarget")) return -1;

        json params = json::object();
        if (paramsJson && paramsJson[0] != '\0')
        {
            try { params = json::parse(paramsJson, nullptr, true, true); }
            catch (...) {}
        }

        bool useRange = params.value("useTimeRange", false);
        double tStart = params.value("timeStart", 0.0);
        double tEnd = params.value("timeEnd", 0.0);
        double tOffset = params.value("timeOffsetTarget", 0.0);
        double maxDt = params.value("maxTimeDiffSec", 0.05);
        bool genPlot = params.value("generatePlot", true);

        size_t n0 = ctx->getSlotSampleCount("imuRef");
        size_t n1 = ctx->getSlotSampleCount("imuTarget");
        if (n0 < 2 || n1 < 2)
        {
            ctx->log(2, "Insufficient IMU samples.");
            return -1;
        }

        std::vector<double> t0(n0), g0x(n0), g0y(n0), g0z(n0), a0x(n0), a0y(n0), a0z(n0);
        std::vector<double> t1(n1), g1x(n1), g1y(n1), g1z(n1), a1x(n1), a1y(n1), a1z(n1);
        size_t cnt = 0;
        ctx->getSlotTime("imuRef", t0.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroXD), g0x.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroYD), g0y.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroZD), g0z.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accXG),  a0x.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accYG),  a0y.data(), n0, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accZG),  a0z.data(), n0, &cnt);

        ctx->getSlotTime("imuTarget", t1.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::gyroXD), g1x.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::gyroYD), g1y.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::gyroZD), g1z.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::accXG),  a1x.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::accYG),  a1y.data(), n1, &cnt);
        ctx->getSlotColumn("imuTarget", static_cast<int>(itemType::accZG),  a1z.data(), n1, &cnt);

        if (tOffset != 0.0)
        {
            for (double& tt : t1) tt += tOffset;
        }

        std::vector<double> ts;
        std::vector<double> rgx, rgy, rgz, tgx, tgy, tgz; // rad/s
        std::vector<double> rax, ray, raz, tax, tay, taz; // m/s^2
        std::vector<double> dgx, dgy, dgz, dax, day, daz; // deg/s, G (for plots & log)

        size_t j = 0;
        for (size_t i = 0; i < n0; ++i)
        {
            if ((i & 0x3fff) == 0)
            {
                if (ctx->isCancelled()) return -2;
                ctx->reportProgress(static_cast<int64_t>(i), static_cast<int64_t>(n0));
            }
            double t = t0[i];
            if (useRange && (t < tStart || t > tEnd)) continue;
            while (j + 1 < n1 && t1[j + 1] < t) ++j;
            if (j + 1 >= n1) break;
            if (t1[j] > t) continue;
            double span = t1[j + 1] - t1[j];
            if (span <= 0.0 || span > maxDt) continue;
            double a = (t - t1[j]) / span;
            auto lerp = [&](const std::vector<double>& v) { return v[j] + a * (v[j + 1] - v[j]); };

            double gx1 = lerp(g1x), gy1 = lerp(g1y), gz1 = lerp(g1z);
            double ax1 = lerp(a1x), ay1 = lerp(a1y), az1 = lerp(a1z);
            if (!std::isfinite(g0x[i]) || !std::isfinite(g0y[i]) || !std::isfinite(g0z[i]) ||
                !std::isfinite(a0x[i]) || !std::isfinite(a0y[i]) || !std::isfinite(a0z[i]) ||
                !std::isfinite(gx1) || !std::isfinite(gy1) || !std::isfinite(gz1) ||
                !std::isfinite(ax1) || !std::isfinite(ay1) || !std::isfinite(az1))
            {
                continue;
            }

            ts.push_back(t);
            rgx.push_back(g0x[i] * w2post::kDeg2Rad);
            rgy.push_back(g0y[i] * w2post::kDeg2Rad);
            rgz.push_back(g0z[i] * w2post::kDeg2Rad);
            tgx.push_back(gx1 * w2post::kDeg2Rad);
            tgy.push_back(gy1 * w2post::kDeg2Rad);
            tgz.push_back(gz1 * w2post::kDeg2Rad);

            rax.push_back(a0x[i] * w2post::kOneG);
            ray.push_back(a0y[i] * w2post::kOneG);
            raz.push_back(a0z[i] * w2post::kOneG);
            tax.push_back(ax1 * w2post::kOneG);
            tay.push_back(ay1 * w2post::kOneG);
            taz.push_back(az1 * w2post::kOneG);

            dgx.push_back(gx1 - g0x[i]);
            dgy.push_back(gy1 - g0y[i]);
            dgz.push_back(gz1 - g0z[i]);
            dax.push_back(ax1 - a0x[i]);
            day.push_back(ay1 - a0y[i]);
            daz.push_back(az1 - a0z[i]);
        }

        if (ts.empty())
        {
            ctx->log(2, "No overlapping IMU epochs found in the selected time range.");
            return 1;
        }

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        auto logAxis = [&](const char* label, const std::vector<double>& v)
        {
            axisStats s = computeStats(v);
            char buf[160];
            std::snprintf(buf, sizeof(buf), "%s: mean=%.6f, rms=%.6f, max=%.6f", label, s.mean, s.rms, s.maxAbs);
            emitLog(buf);
        };

        emitLog("IMU compare");
        emitLog(std::string("Reference: ") + ctx->getSlotFilePath("imuRef"));
        emitLog(std::string("Target   : ") + ctx->getSlotFilePath("imuTarget"));
        emitLog("Matched " + std::to_string(ts.size()) + " IMU epochs.");
        logAxis("dGyroX [deg/s]", dgx);
        logAxis("dGyroY [deg/s]", dgy);
        logAxis("dGyroZ [deg/s]", dgz);
        logAxis("dAccX  [G]    ", dax);
        logAxis("dAccY  [G]    ", day);
        logAxis("dAccZ  [G]    ", daz);

        fs::path srcPath(ctx->getSlotFilePath("imuRef"));
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_imucmp.w2"));

        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            // Gyro rate comparison (W2R-POST-RATECMP + W2R-POST-RATEERR)
            for (size_t i = 0; i < ts.size(); ++i)
            {
                w2post::w2NavCmpPacket pkt{};
                pkt.global = ts[i];
                pkt.enu0[0] = rgx[i];
                pkt.enu0[1] = rgy[i];
                pkt.enu0[2] = rgz[i];
                pkt.enu1[0] = tgx[i];
                pkt.enu1[1] = tgy[i];
                pkt.enu1[2] = tgz[i];
                pkt.flags = 0;
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostRateCmp);
            }
            {
                w2post::w2GnssErrStatPacket errPkt{};
                errPkt.stat = w2post::computeGnssErrStat(rgx, rgy, rgz, tgx, tgy, tgz);
                w2post::writeW2Packet(ofs, errPkt, w2post::kClassPost, w2post::kIdPostRateErr);
            }

            // Accel comparison (W2R-POST-ACELCMP + W2R-POST-ACELERR)
            for (size_t i = 0; i < ts.size(); ++i)
            {
                w2post::w2NavCmpPacket pkt{};
                pkt.global = ts[i];
                pkt.enu0[0] = rax[i];
                pkt.enu0[1] = ray[i];
                pkt.enu0[2] = raz[i];
                pkt.enu1[0] = tax[i];
                pkt.enu1[1] = tay[i];
                pkt.enu1[2] = taz[i];
                pkt.flags = 0;
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostAcelCmp);
            }
            {
                w2post::w2GnssErrStatPacket errPkt{};
                errPkt.stat = w2post::computeGnssErrStat(rax, ray, raz, tax, tay, taz);
                w2post::writeW2Packet(ofs, errPkt, w2post::kClassPost, w2post::kIdPostAcelErr);
            }

            std::string notes = "IMU compare\nReference: " + std::string(ctx->getSlotFilePath("imuRef")) +
                                "\nTarget: " + std::string(ctx->getSlotFilePath("imuTarget")) + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote IMU comparison W2: " + outW2.string()).c_str());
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
            pGyro["title"] = "imuCmp: Gyro Error [deg/s]";
            pGyro["timeDomain"] = "GPS";
            pGyro["series"] = {
                {{"label", "dGyroX [deg/s]"}, {"x", ts}, {"y", dgx}},
                {{"label", "dGyroY [deg/s]"}, {"x", ts}, {"y", dgy}},
                {{"label", "dGyroZ [deg/s]"}, {"x", ts}, {"y", dgz}}
            };
            ctx->addPlot(pGyro.dump().c_str());

            json pAcc;
            pAcc["title"] = "imuCmp: Accel Error [G]";
            pAcc["timeDomain"] = "GPS";
            pAcc["series"] = {
                {{"label", "dAccX [G]"}, {"x", ts}, {"y", dax}},
                {{"label", "dAccY [G]"}, {"x", ts}, {"y", day}},
                {{"label", "dAccZ [G]"}, {"x", ts}, {"y", daz}}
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
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new imuCmpPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
