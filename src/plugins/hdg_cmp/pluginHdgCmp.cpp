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

double wrapDeg180(double deg)
{
    double r = std::fmod(deg + 180.0, 360.0);
    if (r < 0.0) r += 360.0;
    return r - 180.0;
}

double interpAngleDeg(double a0, double a1, double alpha)
{
    return a0 + alpha * wrapDeg180(a1 - a0);
}

static const int kHdgReqItems[] = {
    static_cast<int>(itemType::yaw)
};

class hdgCmpPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "Heading Compare"; }
    const char* description() const override
    {
        return "Compare two yaw/heading streams [deg] with angle wrap handling over a selected time range. Outputs .w2 binary packets.";
    }

    size_t inputSlotCount() const override { return 2; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        static const char* names[2] = {"hdgRef", "hdgTarget"};
        pluginInputSlot slot{};
        slot.slotName = (index < 2) ? names[index] : "hdgRef";
        slot.required = true;
        slot.requiredItems = kHdgReqItems;
        slot.requiredItemCount = 1;
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"useTimeRange\": false,\n"
               "  \"timeStart\": 0.0,\n"
               "  \"timeEnd\": 0.0,\n"
               "  \"timeOffsetTarget\": 0.0,\n"
               "  \"maxTimeDiffSec\": 0.2,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx || !ctx->hasSlot("hdgRef") || !ctx->hasSlot("hdgTarget")) return -1;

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
        double maxDt = params.value("maxTimeDiffSec", 0.2);
        bool genPlot = params.value("generatePlot", true);

        size_t n0 = ctx->getSlotSampleCount("hdgRef");
        size_t n1 = ctx->getSlotSampleCount("hdgTarget");
        if (n0 < 2 || n1 < 2)
        {
            ctx->log(2, "Insufficient heading samples.");
            return -1;
        }

        std::vector<double> t0(n0), y0(n0), t1(n1), y1(n1);
        size_t cnt = 0;
        ctx->getSlotTime("hdgRef", t0.data(), n0, &cnt);
        ctx->getSlotColumn("hdgRef", static_cast<int>(itemType::yaw), y0.data(), n0, &cnt);
        ctx->getSlotTime("hdgTarget", t1.data(), n1, &cnt);
        ctx->getSlotColumn("hdgTarget", static_cast<int>(itemType::yaw), y1.data(), n1, &cnt);

        if (tOffset != 0.0)
        {
            for (double& tt : t1) tt += tOffset;
        }

        std::vector<double> ts, refYawRad, tgtYawRad, errYawDeg;
        std::vector<double> zeroRad, errYawRad, deltaRad;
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
            if (!std::isfinite(y0[i])) continue;
            while (j + 1 < n1 && t1[j + 1] < t) ++j;
            if (j + 1 >= n1) break;
            if (t1[j] > t) continue;
            double span = t1[j + 1] - t1[j];
            if (span <= 0.0 || span > maxDt) continue;
            if (!std::isfinite(y1[j]) || !std::isfinite(y1[j + 1])) continue;
            double alpha = (t - t1[j]) / span;
            double yi = interpAngleDeg(y1[j], y1[j + 1], alpha);
            double dyDeg = wrapDeg180(yi - y0[i]);

            double r0 = y0[i] * w2post::kDeg2Rad;
            double r1 = yi * w2post::kDeg2Rad;
            double dyRad = w2post::wrapRadPi(r1 - r0);
            double e0[3] = {0.0, 0.0, r0};
            double e1[3] = {0.0, 0.0, r1};
            double dlt = w2post::eulerRotationDeltaRad(e0, e1);

            ts.push_back(t);
            refYawRad.push_back(r0);
            tgtYawRad.push_back(r1);
            errYawDeg.push_back(dyDeg);
            zeroRad.push_back(0.0);
            errYawRad.push_back(dyRad);
            deltaRad.push_back(dlt);
        }

        if (ts.empty())
        {
            ctx->log(2, "No overlapping heading epochs found.");
            return 1;
        }

        double sum = 0.0, sumSq = 0.0, maxAbs = 0.0;
        std::vector<double> absErr;
        absErr.reserve(errYawDeg.size());
        for (double e : errYawDeg)
        {
            sum += e;
            sumSq += e * e;
            double ae = std::fabs(e);
            maxAbs = std::max(maxAbs, ae);
            absErr.push_back(ae);
        }
        std::sort(absErr.begin(), absErr.end());
        double n = static_cast<double>(errYawDeg.size());
        double mean = sum / n;
        double rms = std::sqrt(sumSq / n);
        double stdDev = std::sqrt(std::max(0.0, sumSq / n - mean * mean));
        double p95 = absErr[static_cast<size_t>(std::min<size_t>(absErr.size() - 1, static_cast<size_t>(0.95 * absErr.size())))];

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        emitLog("Heading compare");
        emitLog(std::string("Reference: ") + ctx->getSlotFilePath("hdgRef"));
        emitLog(std::string("Target   : ") + ctx->getSlotFilePath("hdgTarget"));
        char buf[200];
        std::snprintf(buf, sizeof(buf),
                      "hdgCmp (%zu epochs): mean=%.4f deg, std=%.4f deg, rms=%.4f deg, p95=%.4f deg, max=%.4f deg",
                      ts.size(), mean, stdDev, rms, p95, maxAbs);
        emitLog(buf);

        fs::path srcPath(ctx->getSlotFilePath("hdgRef"));
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_hdgcmp.w2"));

        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            for (size_t i = 0; i < ts.size(); ++i)
            {
                w2post::w2RpyCmpPacket pkt{};
                pkt.global = ts[i];
                pkt.rpy0[0] = 0.0f;
                pkt.rpy0[1] = 0.0f;
                pkt.rpy0[2] = static_cast<float>(refYawRad[i]);
                pkt.rpy1[0] = 0.0f;
                pkt.rpy1[1] = 0.0f;
                pkt.rpy1[2] = static_cast<float>(tgtYawRad[i]);
                pkt.yaw01 = static_cast<float>(errYawRad[i]);
                pkt.rol01 = 0.0f;
                pkt.delta = static_cast<float>(deltaRad[i]);
                pkt.flags = 0;
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostRpyCmp);
            }
            {
                w2post::w2InsErrStatPacket errPkt{};
                errPkt.stat = w2post::computeInsErrStat(zeroRad, zeroRad, errYawRad, deltaRad);
                w2post::writeW2Packet(ofs, errPkt, w2post::kClassPost, w2post::kIdPostInsRpyErr);
            }

            std::string notes = "Heading compare\nReference: " + std::string(ctx->getSlotFilePath("hdgRef")) +
                                "\nTarget: " + std::string(ctx->getSlotFilePath("hdgTarget")) + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote heading comparison W2: " + outW2.string()).c_str());
            ctx->addOutputFile(outW2.string().c_str());
        }
        else
        {
            ctx->log(2, ("Failed to create output W2 file: " + outW2.string()).c_str());
            return -1;
        }

        if (genPlot)
        {
            json pErr;
            pErr["title"] = "hdgCmp: Yaw Error [deg]";
            pErr["timeDomain"] = "GPS";
            pErr["series"] = {
                {{"label", "dYaw [deg]"}, {"x", ts}, {"y", errYawDeg}}
            };
            ctx->addPlot(pErr.dump().c_str());
        }

        ctx->reportProgress(100, 100);
        return 0;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion() { return LOGDECODER_PLUGIN_API_VERSION; }
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new hdgCmpPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
