#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <Eigen/Dense>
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

Eigen::Matrix3d eulerToDcmBodyToEnu(double rollRad, double pitchRad, double yawRad)
{
    const double cr = std::cos(rollRad),  sr = std::sin(rollRad);
    const double cp = std::cos(pitchRad), sp = std::sin(pitchRad);
    const double cy = std::cos(yawRad),   sy = std::sin(yawRad);

    Eigen::Matrix3d Rz, Ry, Rx;
    Rz << cy, -sy, 0.0,
          sy,  cy, 0.0,
          0.0, 0.0, 1.0;
    Ry << cp,  0.0, sp,
          0.0, 1.0, 0.0,
         -sp,  0.0, cp;
    Rx << 1.0, 0.0, 0.0,
          0.0, cr, -sr,
          0.0, sr,  cr;
    return Rz * Ry * Rx;
}

static const int kInsReprojReqItems[] = {
    static_cast<int>(itemType::latitude),
    static_cast<int>(itemType::longitude),
    static_cast<int>(itemType::hae),
    static_cast<int>(itemType::ve),
    static_cast<int>(itemType::vn),
    static_cast<int>(itemType::roll),
    static_cast<int>(itemType::pitch),
    static_cast<int>(itemType::yaw)
};

class insReprojPlugin : public taskPluginBase
{
public:
    const char* name() const override { return "INS Reprojection"; }
    const char* description() const override
    {
        return "Reproject INS position and velocity to a target point using a body-frame lever arm (X, Y, Z [m]). Outputs .w2 binary packets.";
    }

    size_t inputSlotCount() const override { return 1; }

    pluginInputSlot inputSlot(size_t index) const override
    {
        (void)index;
        pluginInputSlot slot{};
        slot.slotName = "sol";
        slot.required = true;
        slot.requiredItems = kInsReprojReqItems;
        slot.requiredItemCount = sizeof(kInsReprojReqItems) / sizeof(kInsReprojReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"leverArmX\": 0.0,\n"
               "  \"leverArmY\": 0.0,\n"
               "  \"leverArmZ\": 0.0,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx || !ctx->hasSlot("sol")) return -1;

        json params = json::object();
        if (paramsJson && paramsJson[0] != '\0')
        {
            try { params = json::parse(paramsJson, nullptr, true, true); }
            catch (...) {}
        }

        Eigen::Vector3d leverArm(
            params.value("leverArmX", 0.0),
            params.value("leverArmY", 0.0),
            params.value("leverArmZ", 0.0));
        bool genPlot = params.value("generatePlot", true);

        size_t n = ctx->getSlotSampleCount("sol");
        if (n < 2)
        {
            ctx->log(2, "Insufficient INS samples for reprojection.");
            return -1;
        }

        std::vector<double> t(n), lat(n), lon(n), hae(n), ve(n), vn(n), vu(n, 0.0);
        std::vector<double> roll(n), pitch(n), yaw(n);
        std::vector<double> brx(n), bry(n), brz(n);
        size_t cnt = 0;

        ctx->getSlotTime("sol", t.data(), n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::latitude),  lat.data(),   n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::longitude), lon.data(),   n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::hae),       hae.data(),   n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::ve),        ve.data(),    n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::vn),        vn.data(),    n, &cnt);
        if (!ctx->getSlotColumn("sol", static_cast<int>(itemType::vu), vu.data(), n, &cnt))
        {
            if (ctx->getSlotColumn("sol", static_cast<int>(itemType::vd), vu.data(), n, &cnt))
            {
                for (double& v : vu) v = -v;
            }
        }
        ctx->getSlotColumn("sol", static_cast<int>(itemType::roll),  roll.data(),  n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::pitch), pitch.data(), n, &cnt);
        ctx->getSlotColumn("sol", static_cast<int>(itemType::yaw),   yaw.data(),   n, &cnt);

        bool hasBodyRate =
            ctx->getSlotColumn("sol", static_cast<int>(itemType::brXD), brx.data(), n, &cnt) &&
            ctx->getSlotColumn("sol", static_cast<int>(itemType::brYD), bry.data(), n, &cnt) &&
            ctx->getSlotColumn("sol", static_cast<int>(itemType::brZD), brz.data(), n, &cnt);

        std::vector<std::string> logLines;
        auto emitLog = [&](const std::string& msg)
        {
            ctx->log(0, msg.c_str());
            logLines.push_back(msg);
        };

        char infoBuf[160];
        std::snprintf(infoBuf, sizeof(infoBuf),
                      "insReproj: N=%zu, leverArm=(%.4f, %.4f, %.4f) m, bodyRates=%s",
                      n, leverArm.x(), leverArm.y(), leverArm.z(), hasBodyRate ? "direct" : "euler-diff");
        emitLog(infoBuf);

        std::vector<double> outLat(n), outLon(n), outHae(n), outVe(n), outVn(n), outVu(n);
        std::vector<double> dE(n), dN(n), dU(n);

        for (size_t i = 0; i < n; ++i)
        {
            if ((i & 0x3fff) == 0)
            {
                if (ctx->isCancelled()) return -2;
                ctx->reportProgress(static_cast<int64_t>(i), static_cast<int64_t>(n));
            }

            double rRad = roll[i] * w2post::kDeg2Rad;
            double pRad = pitch[i] * w2post::kDeg2Rad;
            double yRad = yaw[i] * w2post::kDeg2Rad;

            Eigen::Matrix3d cbn = eulerToDcmBodyToEnu(rRad, pRad, yRad);
            Eigen::Vector3d dpEnu = cbn * leverArm;

            double latRad = lat[i] * w2post::kDeg2Rad;
            double sinLat = std::sin(latRad);
            double cosLat = std::max(1e-6, std::cos(latRad));
            double w = std::sqrt(1.0 - kWgs84E2 * sinLat * sinLat);
            double rn = kWgs84A / w;
            double rm = kWgs84A * (1.0 - kWgs84E2) / (w * w * w);

            dE[i] = dpEnu.x();
            dN[i] = dpEnu.y();
            dU[i] = dpEnu.z();

            outLat[i] = lat[i] + (dpEnu.y() / (rm + hae[i])) * w2post::kRad2Deg;
            outLon[i] = lon[i] + (dpEnu.x() / ((rn + hae[i]) * cosLat)) * w2post::kRad2Deg;
            outHae[i] = hae[i] + dpEnu.z();

            // Velocity lever-arm correction: v_proj = v + C_b^n * (omega_b x l_b)
            Eigen::Vector3d dvEnu = Eigen::Vector3d::Zero();
            if (hasBodyRate)
            {
                Eigen::Vector3d omegaB(brx[i] * w2post::kDeg2Rad, bry[i] * w2post::kDeg2Rad, brz[i] * w2post::kDeg2Rad);
                dvEnu = cbn * omegaB.cross(leverArm);
            }
            else if (i > 0)
            {
                double dt = t[i] - t[i - 1];
                if (dt > 1e-6 && dt < 2.0)
                {
                    Eigen::Matrix3d cbnPrev = eulerToDcmBodyToEnu(
                        roll[i - 1] * w2post::kDeg2Rad, pitch[i - 1] * w2post::kDeg2Rad, yaw[i - 1] * w2post::kDeg2Rad);
                    dvEnu = ((cbn - cbnPrev) / dt) * leverArm;
                }
            }

            outVe[i] = ve[i] + dvEnu.x();
            outVn[i] = vn[i] + dvEnu.y();
            outVu[i] = vu[i] + dvEnu.z();
        }

        fs::path srcPath(ctx->getSlotFilePath("sol"));
        fs::path outW2 = w2post::ensureUniquePath(
            srcPath.parent_path() / (srcPath.stem().string() + "_proj.w2"));

        std::ofstream ofs(outW2, std::ios::binary);
        if (ofs.is_open())
        {
            for (size_t i = 0; i < n; ++i)
            {
                w2post::w2InsPvatPacket pkt{};
                pkt.time = t[i];
                pkt.x[0] = outLat[i] * w2post::kDeg2Rad; // rad (matches W2R-POST-INS-PVAT)
                pkt.x[1] = outLon[i] * w2post::kDeg2Rad; // rad
                pkt.x[2] = outHae[i];                    // m
                pkt.x[3] = outVe[i];                     // m/s
                pkt.x[4] = outVn[i];                     // m/s
                pkt.x[5] = outVu[i];                     // m/s
                pkt.x[6] = roll[i] * w2post::kDeg2Rad;   // rad
                pkt.x[7] = pitch[i] * w2post::kDeg2Rad;  // rad
                pkt.x[8] = yaw[i] * w2post::kDeg2Rad;    // rad
                w2post::writeW2Packet(ofs, pkt, w2post::kClassPost, w2post::kIdPostInsPvat);
            }

            std::string notes = "INS Reproj\nSource: " + std::string(ctx->getSlotFilePath("sol")) + "\n";
            w2post::writeW2NotesAndLogs(ofs, notes, logLines);
            ofs.close();

            ctx->log(0, ("Wrote reprojected INS W2: " + outW2.string()).c_str());
            ctx->addOutputFile(outW2.string().c_str());
        }
        else
        {
            ctx->log(2, ("Failed to create output W2 file: " + outW2.string()).c_str());
            return -1;
        }

        if (genPlot)
        {
            json pOff;
            pOff["title"] = "insReproj: Lever-Arm Offset ENU [m]";
            pOff["timeDomain"] = "GPS";
            pOff["series"] = {
                {{"label", "dE [m]"}, {"x", t}, {"y", dE}},
                {{"label", "dN [m]"}, {"x", t}, {"y", dN}},
                {{"label", "dU [m]"}, {"x", t}, {"y", dU}}
            };
            ctx->addPlot(pOff.dump().c_str());
        }

        ctx->reportProgress(100, 100);
        return 0;
    }
};

} // namespace

extern "C"
{
    LOGDECODER_PLUGIN_API uint32_t logdecoderPluginApiVersion() { return LOGDECODER_PLUGIN_API_VERSION; }
    LOGDECODER_PLUGIN_API taskPluginBase* createLogdecoderPlugin() { return new insReprojPlugin(); }
    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin) { delete plugin; }
}
