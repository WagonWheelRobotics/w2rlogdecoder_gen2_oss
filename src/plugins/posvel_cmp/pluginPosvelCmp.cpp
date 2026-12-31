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

constexpr double kWgs84A = 6378137.0;
constexpr double kWgs84E2 = 6.69437999014e-3;

double wrapDeg180(double deg)
{
    double r = std::fmod(deg + 180.0, 360.0);
    if (r < 0.0) r += 360.0;
    return r - 180.0;
}

void llhToLocalEnu(double latOriginDeg, double lonOriginDeg, double hOrigin,
                   double latDeg, double lonDeg, double h,
                   double& e, double& n, double& u)
{
    double latRad = latOriginDeg * w2post::kDeg2Rad;
    double sinLat = std::sin(latRad);
    double cosLat = std::cos(latRad);
    double w = std::sqrt(1.0 - kWgs84E2 * sinLat * sinLat);
    double rn = kWgs84A / w;
    double rm = kWgs84A * (1.0 - kWgs84E2) / (w * w * w);

    n = (latDeg - latOriginDeg) * w2post::kDeg2Rad * (rm + hOrigin);
    e = wrapDeg180(lonDeg - lonOriginDeg) * w2post::kDeg2Rad * (rn + hOrigin) * cosLat;
    u = h - hOrigin;
}

double rmsVec(const std::vector<double>& v)
{
    if (v.empty()) return 0.0;
    double s = 0.0;
    for (double x : v) s += x * x;
    return std::sqrt(s / static_cast<double>(v.size()));
}

static const int kPosReqItems[] = {
    static_cast<int>(itemType::latitude),
    static_cast<int>(itemType::longitude),
    static_cast<int>(itemType::hae)
};

class posvelCmpPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "Position & Velocity Compare"; }
    const char* description() const override
    {
        return "Compare two GNSS/INS Position & Velocity solutions in local ENU frame over a selected time range. Outputs .w2 binary packets.";
    }

    size_t inputSlotCount() const override { return 2; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        static const char* names[2] = {"posRef", "posTarget"};
        pluginInputSlot slot{};
        slot.slotName = (index < 2) ? names[index] : "posRef";
        slot.required = true;
        slot.requiredItems = kPosReqItems;
        slot.requiredItemCount = sizeof(kPosReqItems) / sizeof(kPosReqItems[0]);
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
        if (!ctx || !ctx->hasSlot("posRef") || !ctx->hasSlot("posTarget")) return -1;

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

        size_t n0 = ctx->getSlotSampleCount("posRef");
        size_t n1 = ctx->getSlotSampleCount("posTarget");
        if (n0 < 2 || n1 < 2)
        {
            ctx->log(2, "Insufficient position samples.");
            return -1;
        }

        std::vector<double> t0(n0), lat0(n0), lon0(n0), h0(n0);
        std::vector<double> t1(n1), lat1(n1), lon1(n1), h1(n1);
        size_t cnt = 0;
        ctx->getSlotTime("posRef", t0.data(), n0, &cnt);
        ctx->getSlotColumn("posRef", static_cast<int>(itemType::latitude),  lat0.data(), n0, &cnt);
        ctx->getSlotColumn("posRef", static_cast<int>(itemType::longitude), lon0.data(), n0, &cnt);
        ctx->getSlotColumn("posRef", static_cast<int>(itemType::hae),       h0.data(),   n0, &cnt);

        ctx->getSlotTime("posTarget", t1.data(), n1, &cnt);
        ctx->getSlotColumn("posTarget", static_cast<int>(itemType::latitude),  lat1.data(), n1, &cnt);
        ctx->getSlotColumn("posTarget", static_cast<int>(itemType::longitude), lon1.data(), n1, &cnt);
        ctx->getSlotColumn("posTarget", static_cast<int>(itemType::hae),       h1.data(),   n1, &cnt);

        std::vector<double> ve0(n0), vn0(n0), vu0(n0), ve1(n1), vn1(n1), vu1(n1);
        bool hasVel = ctx->getSlotColumn("posRef", static_cast<int>(itemType::ve), ve0.data(), n0, &cnt) &&
                      ctx->getSlotColumn("posRef", static_cast<int>(itemType::vn), vn0.data(), n0, &cnt) &&
                      ctx->getSlotColumn("posTarget", static_cast<int>(itemType::ve), ve1.data(), n1, &cnt) &&
                      ctx->getSlotColumn("posTarget", static_cast<int>(itemType::vn), vn1.data(), n1, &cnt);
        if (hasVel)
        {
            if (!ctx->getSlotColumn("posRef", static_cast<int>(itemType::vu), vu0.data(), n0, &cnt))
            {
                if (ctx->getSlotColumn("posRef", static_cast<int>(itemType::vd), vu0.data(), n0, &cnt))
                {
                    for (double& v : vu0) v = -v;
                }
                else hasVel = false;
            }
            if (hasVel && !ctx->getSlotColumn("posTarget", static_cast<int>(itemType::vu), vu1.data(), n1, &cnt))
            {
                if (ctx->getSlotColumn("posTarget", static_cast<int>(itemType::vd), vu1.data(), n1, &cnt))
                {
                    for (double& v : vu1) v = -v;
                }
                else hasVel = false;
            }
        }

        if (tOffset != 0.0)
        {
            for (double& tt : t1) tt += tOffset;
        }

        std::vector<double> ts;
        std::vector<double> pe0, pn0, pu0, pe1, pn1, pu1;
        std::vector<double> refVe, refVn, refVu, tgtVe, tgtVn, tgtVu;
        std::vector<double> de, dn, du, dve, dvn, dvu;

        bool hasOrigin = false;
        double orgLat = 0.0, orgLon = 0.0, orgH = 0.0;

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

            double latT = lerp(lat1), lonT = lerp(lon1), hT = lerp(h1);
            if (!std::isfinite(lat0[i]) || !std::isfinite(lon0[i]) || !std::isfinite(h0[i]) ||
                !std::isfinite(latT) || !std::isfinite(lonT) || !std::isfinite(hT))
            {
                continue;
            }

            if (!hasOrigin)
            {
                orgLat = lat0[i];
                orgLon = lon0[i];
                orgH = h0[i];
                hasOrigin = true;
            }

            double e0 = 0.0, n0m = 0.0, u0 = 0.0;
            double e1 = 0.0, n1m = 0.0, u1 = 0.0;
            llhToLocalEnu(orgLat, orgLon, orgH, lat0[i], lon0[i], h0[i], e0, n0m, u0);
            llhToLocalEnu(orgLat, orgLon, orgH, latT, lonT, hT, e1, n1m, u1);

            ts.push_back(t);
            pe0.push_back(e0); pn0.push_back(n0m); pu0.push_back(u0);
            pe1.push_back(e1); pn1.push_back(n1m); pu1.push_back(u1);
            de.push_back(e1 - e0); dn.push_back(n1m - n0m); du.push_back(u1 - u0);

            if (hasVel)
            {
                double v1e = lerp(ve1), v1n = lerp(vn1), v1u = lerp(vu1);
                refVe.push_back(ve0[i]); refVn.push_back(vn0[i]); refVu.push_back(vu0[i]);
                tgtVe.push_back(v1e);    tgtVn.push_back(v1n);    tgtVu.push_back(v1u);
                dve.push_back(v1e - ve0[i]);
                dvn.push_back(v1n - vn0[i]);
                dvu.push_back(v1u - vu0[i]);
            }
        }

        if (ts.empty())
        {
            ctx->log(2, "No overlapping position epochs found.");
            return 1;
        }

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        emitLog("Position/Velocity compare");
        emitLog(std::string("Reference: ") + ctx->getSlotFilePath("posRef"));
        emitLog(std::string("Target   : ") + ctx->getSlotFilePath("posTarget"));

        char buf[256];
        double rmsE = rmsVec(de), rmsN = rmsVec(dn), rmsU = rmsVec(du);
        std::snprintf(buf, sizeof(buf),
                      "posvelCmp (%zu epochs) Pos RMS [m]: E=%.4f, N=%.4f, U=%.4f, 2D=%.4f, 3D=%.4f",
                      ts.size(), rmsE, rmsN, rmsU,
                      std::hypot(rmsE, rmsN), std::sqrt(rmsE * rmsE + rmsN * rmsN + rmsU * rmsU));
        emitLog(buf);
        if (hasVel)
        {
            std::snprintf(buf, sizeof(buf),
                          "posvelCmp Vel RMS [m/s]: Ve=%.4f, Vn=%.4f, Vu=%.4f",
                          rmsVec(dve), rmsVec(dvn), rmsVec(dvu));
            emitLog(buf);
        }

        fs::path srcPath(ctx->getSlotFilePath("posRef"));
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_posvelcmp.w2"));

        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            // Position comparison (W2R-POST-POSCMP + W2R-POST-POSERR)
            for (size_t i = 0; i < ts.size(); ++i)
            {
                w2post::w2NavCmpPacket pkt{};
                pkt.global = ts[i];
                pkt.enu0[0] = pe0[i]; pkt.enu0[1] = pn0[i]; pkt.enu0[2] = pu0[i];
                pkt.enu1[0] = pe1[i]; pkt.enu1[1] = pn1[i]; pkt.enu1[2] = pu1[i];
                pkt.flags = 0;
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostPosCmp);
            }
            {
                w2post::w2GnssErrStatPacket errPkt{};
                errPkt.stat = w2post::computeGnssErrStat(pe0, pn0, pu0, pe1, pn1, pu1);
                w2post::writeW2Packet(ofs, errPkt, w2post::kClassPost, w2post::kIdPostPosErr);
            }

            // Velocity comparison (W2R-POST-VELCMP + W2R-POST-VELERR)
            if (hasVel)
            {
                for (size_t i = 0; i < ts.size(); ++i)
                {
                    w2post::w2NavCmpPacket pkt{};
                    pkt.global = ts[i];
                    pkt.enu0[0] = refVe[i]; pkt.enu0[1] = refVn[i]; pkt.enu0[2] = refVu[i];
                    pkt.enu1[0] = tgtVe[i]; pkt.enu1[1] = tgtVn[i]; pkt.enu1[2] = tgtVu[i];
                    pkt.flags = 0;
                    w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostVelCmp);
                }
                w2post::w2GnssErrStatPacket errPkt{};
                errPkt.stat = w2post::computeGnssErrStat(refVe, refVn, refVu, tgtVe, tgtVn, tgtVu);
                w2post::writeW2Packet(ofs, errPkt, w2post::kClassPost, w2post::kIdPostVelErr);
            }

            std::string notes = "Position/Velocity compare\nReference: " + std::string(ctx->getSlotFilePath("posRef")) +
                                "\nTarget: " + std::string(ctx->getSlotFilePath("posTarget")) + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote posvel comparison W2: " + outW2.string()).c_str());
            ctx->addOutputFile(outW2.string().c_str());
        }
        else
        {
            ctx->log(2, ("Failed to create output W2 file: " + outW2.string()).c_str());
            return -1;
        }

        if (genPlot)
        {
            json pPos;
            pPos["title"] = "posvelCmp: Position Error ENU [m]";
            pPos["timeDomain"] = "GPS";
            pPos["series"] = {
                {{"label", "dE [m]"}, {"x", ts}, {"y", de}},
                {{"label", "dN [m]"}, {"x", ts}, {"y", dn}},
                {{"label", "dU [m]"}, {"x", ts}, {"y", du}}
            };
            ctx->addPlot(pPos.dump().c_str());

            if (hasVel)
            {
                json pVel;
                pVel["title"] = "posvelCmp: Velocity Error ENU [m/s]";
                pVel["timeDomain"] = "GPS";
                pVel["series"] = {
                    {{"label", "dVe [m/s]"}, {"x", ts}, {"y", dve}},
                    {{"label", "dVn [m/s]"}, {"x", ts}, {"y", dvn}},
                    {{"label", "dVu [m/s]"}, {"x", ts}, {"y", dvu}}
                };
                ctx->addPlot(pVel.dump().c_str());
            }
        }

        ctx->reportProgress(100, 100);
        return 0;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion() { return LOGDECODER_PLUGIN_API_VERSION; }
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new posvelCmpPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
