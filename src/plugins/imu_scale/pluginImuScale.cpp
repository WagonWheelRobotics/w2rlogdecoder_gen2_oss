#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <Eigen/Dense>
#include <nlohmann/json.hpp>

#include "pluginApi.h"
#include "schema/itemTypes.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{

// Decompose 4x4 affine calibration matrix M into M3 = R * A * S and input offset b
// Cor = R * A * S * (Raw + b)
void decompScaleMat2(const Eigen::Matrix4d& mat,
                     Eigen::Matrix3d& outR,
                     Eigen::Matrix3d& outS,
                     Eigen::Matrix3d& outA,
                     Eigen::Vector3d& outB)
{
    Eigen::Matrix3d M = mat.block<3, 3>(0, 0);
    Eigen::Vector3d bPrime = mat.block<3, 1>(0, 3);

    Eigen::Vector3d scaleFactors;
    for (int i = 0; i < 3; ++i)
    {
        scaleFactors(i) = M.col(i).norm();
    }
    outS = scaleFactors.asDiagonal();

    Eigen::Matrix3d mPrime = M * outS.inverse();
    Eigen::JacobiSVD<Eigen::Matrix3d> svd(mPrime, Eigen::ComputeFullU | Eigen::ComputeFullV);
    outR = svd.matrixU() * svd.matrixV().transpose();

    Eigen::Matrix3d A = outR.transpose() * mPrime;
    for (int i = 0; i < 3; ++i)
    {
        if (std::fabs(A(i, i)) > 1e-12)
        {
            A.row(i) /= A(i, i);
        }
    }
    outA = A;
    outB = outS.inverse() * outA.inverse() * outR.inverse() * bPrime;
}

bool solveAffineLeastSquares(const std::vector<Eigen::Vector3d>& rawSamples,
                             const std::vector<Eigen::Vector3d>& refSamples,
                             Eigen::Matrix4d& outM)
{
    size_t n = std::min(rawSamples.size(), refSamples.size());
    if (n < 10) return false;

    // Normal equations: (X^T X) * W = (X^T Y), where X is [raw_x, raw_y, raw_z, 1]
    Eigen::Matrix4d xtx = Eigen::Matrix4d::Zero();
    Eigen::Matrix4d xty = Eigen::Matrix4d::Zero();

    for (size_t i = 0; i < n; ++i)
    {
        Eigen::Vector4d x(rawSamples[i](0), rawSamples[i](1), rawSamples[i](2), 1.0);
        Eigen::Vector4d y(refSamples[i](0), refSamples[i](1), refSamples[i](2), 1.0);
        xtx.noalias() += x * x.transpose();
        xty.noalias() += x * y.transpose();
    }

    Eigen::PartialPivLU<Eigen::Matrix4d> lu(xtx);
    if (std::fabs(lu.determinant()) < 1e-18)
    {
        return false;
    }

    Eigen::Matrix4d W = lu.solve(xty); // y^T = x^T * W  =>  y = W^T * x
    outM = W.transpose();
    outM.row(3) << 0.0, 0.0, 0.0, 1.0;
    return true;
}

static const int kImuScaleReqItems[] = {
    static_cast<int>(itemType::gyroXD),
    static_cast<int>(itemType::gyroYD),
    static_cast<int>(itemType::gyroZD),
    static_cast<int>(itemType::accXG),
    static_cast<int>(itemType::accYG),
    static_cast<int>(itemType::accZG)
};

class imuScalePlugin : public taskPluginBase
{
public:
    const char* name() const override
    {
        return "IMU Scale & Alignment Calibration";
    }

    const char* description() const override
    {
        return "Estimate 4x4 gyro/accel scale, misalignment, rotation (SVD), and offset against a reference IMU.";
    }

    size_t inputSlotCount() const override
    {
        return 3;
    }

    pluginInputSlot inputSlot(size_t index) const override
    {
        static const char* names[3] = {"imuRef", "imuTarget0", "imuTarget1"};
        pluginInputSlot slot{};
        slot.slotName = (index < 3) ? names[index] : "imuRef";
        slot.required = (index < 2);
        slot.requiredItems = kImuScaleReqItems;
        slot.requiredItemCount = sizeof(kImuScaleReqItems) / sizeof(kImuScaleReqItems[0]);
        return slot;
    }

    const char* defaultParamsJson() const override
    {
        return "{\n"
               "  \"maxTimeDiffSec\": 0.05,\n"
               "  \"generatePlot\": true\n"
               "}";
    }

    int run(hostContext* ctx, const char* paramsJson) override
    {
        if (!ctx || !ctx->hasSlot("imuRef")) return -1;

        json params = json::object();
        if (paramsJson && paramsJson[0] != '\0')
        {
            try { params = json::parse(paramsJson, nullptr, true, true); }
            catch (...) {}
        }
        double maxDt = params.value("maxTimeDiffSec", 0.05);
        bool genPlot = params.value("generatePlot", true);

        size_t nRef = ctx->getSlotSampleCount("imuRef");
        if (nRef < 20)
        {
            ctx->log(2, "Reference IMU has fewer than 20 samples.");
            return -1;
        }

        std::vector<double> rT(nRef), rGx(nRef), rGy(nRef), rGz(nRef), rAx(nRef), rAy(nRef), rAz(nRef);
        size_t cnt = 0;
        ctx->getSlotTime("imuRef", rT.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroXD), rGx.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroYD), rGy.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::gyroZD), rGz.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accXG),  rAx.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accYG),  rAy.data(), nRef, &cnt);
        ctx->getSlotColumn("imuRef", static_cast<int>(itemType::accZG),  rAz.data(), nRef, &cnt);

        const char* targets[2] = {"imuTarget0", "imuTarget1"};
        int solvedCount = 0;

        for (int tIdx = 0; tIdx < 2; ++tIdx)
        {
            if (ctx->isCancelled()) return -2;
            const char* tSlot = targets[tIdx];
            if (!ctx->hasSlot(tSlot)) continue;

            size_t nTgt = ctx->getSlotSampleCount(tSlot);
            if (nTgt < 20)
            {
                ctx->log(1, (std::string(tSlot) + ": too few samples, skipping.").c_str());
                continue;
            }

            std::vector<double> tT(nTgt), tGx(nTgt), tGy(nTgt), tGz(nTgt), tAx(nTgt), tAy(nTgt), tAz(nTgt);
            ctx->getSlotTime(tSlot, tT.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::gyroXD), tGx.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::gyroYD), tGy.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::gyroZD), tGz.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::accXG),  tAx.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::accYG),  tAy.data(), nTgt, &cnt);
            ctx->getSlotColumn(tSlot, static_cast<int>(itemType::accZG),  tAz.data(), nTgt, &cnt);

            // Match target samples to reference via linear interpolation on synced GPS time
            std::vector<Eigen::Vector3d> rawG, refG, rawA, refA;
            std::vector<double> matchedTime;
            rawG.reserve(nTgt);
            refG.reserve(nTgt);
            rawA.reserve(nTgt);
            refA.reserve(nTgt);
            matchedTime.reserve(nTgt);

            size_t refCursor = 0;
            for (size_t i = 0; i < nTgt; ++i)
            {
                if ((i & 0x3fff) == 0)
                {
                    if (ctx->isCancelled()) return -2;
                    ctx->reportProgress(static_cast<int64_t>(i), static_cast<int64_t>(nTgt));
                }
                double tt = tT[i];
                while (refCursor + 1 < nRef && rT[refCursor + 1] < tt)
                {
                    ++refCursor;
                }
                if (refCursor + 1 >= nRef) break;
                if (rT[refCursor] > tt) continue;

                double span = rT[refCursor + 1] - rT[refCursor];
                if (span <= 0.0 || span > maxDt) continue;
                double alpha = (tt - rT[refCursor]) / span;

                auto lerp = [&](const std::vector<double>& v) -> double
                {
                    return v[refCursor] + alpha * (v[refCursor + 1] - v[refCursor]);
                };

                rawG.emplace_back(tGx[i], tGy[i], tGz[i]);
                refG.emplace_back(lerp(rGx), lerp(rGy), lerp(rGz));
                rawA.emplace_back(tAx[i], tAy[i], tAz[i]);
                refA.emplace_back(lerp(rAx), lerp(rAy), lerp(rAz));
                matchedTime.push_back(tt);
            }

            ctx->log(0, (std::string(tSlot) + ": matched " + std::to_string(matchedTime.size()) + " synchronized epochs.").c_str());

            Eigen::Matrix4d mGyro, mAcel;
            if (!solveAffineLeastSquares(rawG, refG, mGyro) ||
                !solveAffineLeastSquares(rawA, refA, mAcel))
            {
                ctx->log(2, (std::string(tSlot) + ": least-squares matrix solve failed (singular or too few points).").c_str());
                continue;
            }

            Eigen::Matrix3d Rg, Sg, Ag, Ra, Sa, Aa;
            Eigen::Vector3d bg, ba;
            decompScaleMat2(mGyro, Rg, Sg, Ag, bg);
            decompScaleMat2(mAcel, Ra, Sa, Aa, ba);

            auto mat4ToArr = [](const Eigen::Matrix4d& m, json& arr)
            {
                for (int r = 0; r < 4; ++r)
                {
                    for (int c = 0; c < 4; ++c)
                    {
                        arr.push_back(m(r, c));
                    }
                }
            };
            auto mat3ToArr = [](const Eigen::Matrix3d& m) -> json
            {
                json arr = json::array();
                for (int r = 0; r < 3; ++r)
                {
                    for (int c = 0; c < 3; ++c)
                    {
                        arr.push_back(m(r, c));
                    }
                }
                return arr;
            };

            json calibArr = json::array();
            mat4ToArr(mGyro, calibArr);
            mat4ToArr(mAcel, calibArr);

            json outJson;
            outJson["imuScaleCalib"] = calibArr;
            outJson["imu2body"] = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
            outJson["masterToSlave"] = {0.0, 0.0, 0.0};
            outJson["gyroTimeOffset"] = 0.0;
            outJson["acelTimeOffset"] = 0.0;
            outJson["decomposed"] = {
                {"gyro", {
                    {"R", mat3ToArr(Rg)},
                    {"S", {Sg(0, 0), Sg(1, 1), Sg(2, 2)}},
                    {"A", mat3ToArr(Ag)},
                    {"b", {bg(0), bg(1), bg(2)}}
                }},
                {"acel", {
                    {"R", mat3ToArr(Ra)},
                    {"S", {Sa(0, 0), Sa(1, 1), Sa(2, 2)}},
                    {"A", mat3ToArr(Aa)},
                    {"b", {ba(0), ba(1), ba(2)}}
                }}
            };

            fs::path srcPath(ctx->getSlotFilePath(tSlot));
            fs::path outPath = srcPath.parent_path() / (srcPath.stem().string() + "_" + std::to_string(tIdx) + "_scale.json");
            std::ofstream ofs(outPath);
            if (ofs.is_open())
            {
                ofs << outJson.dump(2) << "\n";
                ofs.close();
                ctx->log(0, ("Wrote scale calibration JSON: " + outPath.string()).c_str());
                ctx->addOutputFile(outPath.string().c_str());
            }

            if (genPlot && !matchedTime.empty())
            {
                size_t step = std::max<size_t>(1, matchedTime.size() / 4000);
                std::vector<double> px, pRefGx, pCorGx;
                for (size_t i = 0; i < matchedTime.size(); i += step)
                {
                    Eigen::Vector4d v(rawG[i](0), rawG[i](1), rawG[i](2), 1.0);
                    Eigen::Vector4d c = mGyro * v;
                    px.push_back(matchedTime[i]);
                    pRefGx.push_back(refG[i](0));
                    pCorGx.push_back(c(0));
                }
                json plotSpec;
                plotSpec["title"] = std::string("IMU Scale Validation Gyro X #") + std::to_string(tIdx);
                plotSpec["timeDomain"] = "GPS";
                plotSpec["series"] = {
                    {{"label", "ref_gyro_x"}, {"x", px}, {"y", pRefGx}},
                    {{"label", "cal_gyro_x"}, {"x", px}, {"y", pCorGx}}
                };
                ctx->addPlot(plotSpec.dump().c_str());
            }

            ++solvedCount;
        }

        ctx->reportProgress(100, 100);
        return (solvedCount > 0) ? 0 : 1;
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
        return new imuScalePlugin();
    }

    LOGDECODER_PLUGIN_API void destroyLogdecoderPlugin(taskPluginBase* plugin)
    {
        delete plugin;
    }
}
