#ifndef W2_PACKET_WRITER_H__
#define W2_PACKET_WRITER_H__

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace w2post
{

constexpr uint8_t kW2Hdr0 = 'W';
constexpr uint8_t kW2Hdr1 = '2';
constexpr uint8_t kClassPost = 0x51;

constexpr uint8_t kIdPostPosCmp    = 0x1a;
constexpr uint8_t kIdPostVelCmp    = 0x1b;
constexpr uint8_t kIdPostInsPvat   = 0x1d;
constexpr uint8_t kIdPostRpyCmp    = 0x1e;
constexpr uint8_t kIdCorImuRate    = 0x20;
constexpr uint8_t kIdCorImuDelta   = 0x40;
constexpr uint8_t kIdPostPosErr    = 0x94;
constexpr uint8_t kIdPostVelErr    = 0x95;
constexpr uint8_t kIdPostInsRpyErr = 0x96;
constexpr uint8_t kIdPostRateErr   = 0x97;
constexpr uint8_t kIdPostRateCmp   = 0x98;
constexpr uint8_t kIdPostAcelCmp   = 0x99;
constexpr uint8_t kIdPostNotes     = 0x9a;
constexpr uint8_t kIdPostLog       = 0x9b;
constexpr uint8_t kIdPostAcelErr   = 0x9c;

constexpr uint32_t kW2ImuFlagHasGlobal = 1u;
constexpr uint32_t kW2ImuFlagHasLocal  = 2u;
constexpr uint32_t kW2ImuFlagHasTemp   = 4u;
constexpr uint32_t kW2ImuFlagHasTempLp = 8u;

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg2Rad = kPi / 180.0;
constexpr double kRad2Deg = 180.0 / kPi;
constexpr double kOneG = 9.80665;

#pragma pack(push, 1)

struct gnssErrStat
{
    double stddev[5]; // e, n, u, 2d, 3d
    double rmse[5];   // e, n, u, 2d, 3d
    double mean[5];   // e, n, u, 2d, 3d
    double mae[5];    // e, n, u, 2d, 3d
    double peak[5];   // e, n, u, 2d, 3d
};

struct insErrStat
{
    double stddev[4]; // r, p, y, frame
    double rmse[4];   // r, p, y, frame
    double mean[4];   // r, p, y, frame
    double mae[4];    // r, p, y, frame
    double peak[4];   // r, p, y, frame
};

struct w2NavCmpPacket
{
    uint8_t hdr[4];
    uint16_t length;
    double global;
    double enu0[3];
    double enu1[3];
    uint32_t flags;
    uint16_t csum;
};

struct w2RpyCmpPacket
{
    uint8_t hdr[4];
    uint16_t length;
    double global;
    float rpy0[3];
    float rpy1[3];
    float yaw01;
    float rol01;
    float delta;
    uint32_t flags;
    uint16_t csum;
};

struct w2ImuPacket
{
    uint8_t hdr[4];
    uint16_t length;
    double global;
    double local;
    float temp[2];
    double gyro[3];
    double acel[3];
    uint32_t flags;
    uint16_t csum;
};

struct w2InsPvatPacket
{
    uint8_t hdr[4];
    uint16_t length;
    double time;
    double x[9]; // lat[rad], lon[rad], hae[m], ve, vn, vu [m/s], roll, pitch, yaw [rad]
    uint16_t csum;
};

struct w2GnssErrStatPacket
{
    uint8_t hdr[4];
    uint16_t length;
    gnssErrStat stat;
    uint16_t csum;
};

struct w2InsErrStatPacket
{
    uint8_t hdr[4];
    uint16_t length;
    insErrStat stat;
    uint16_t csum;
};

#pragma pack(pop)

inline void updateW2Checksum(uint8_t* buf)
{
    uint16_t payloadLen = static_cast<uint16_t>(buf[4]) | (static_cast<uint16_t>(buf[5]) << 8);
    uint16_t checkLen = static_cast<uint16_t>(payloadLen + 4u); // class + id + len(2) + payload
    uint8_t ckA = 0;
    uint8_t ckB = 0;
    for (uint16_t i = 0; i < checkLen; ++i)
    {
        ckA = static_cast<uint8_t>(ckA + buf[2 + i]);
        ckB = static_cast<uint8_t>(ckB + ckA);
    }
    buf[2 + checkLen] = ckA;
    buf[3 + checkLen] = ckB;
}

template <typename T>
inline void writeW2Packet(std::ofstream& ofs, T& pkt, uint8_t classId, uint8_t packetId)
{
    pkt.hdr[0] = kW2Hdr0;
    pkt.hdr[1] = kW2Hdr1;
    pkt.hdr[2] = classId;
    pkt.hdr[3] = packetId;
    pkt.length = static_cast<uint16_t>(sizeof(T) - 8);
    updateW2Checksum(reinterpret_cast<uint8_t*>(&pkt));
    ofs.write(reinterpret_cast<const char*>(&pkt), static_cast<std::streamsize>(sizeof(T)));
}

inline void writeW2String(std::ofstream& ofs, uint8_t classId, uint8_t packetId, const std::string& str)
{
    size_t len = str.size();
    if (len > 65535 - 8) len = 65535 - 8;
    std::vector<uint8_t> buf(len + 8, 0);
    buf[0] = kW2Hdr0;
    buf[1] = kW2Hdr1;
    buf[2] = classId;
    buf[3] = packetId;
    buf[4] = static_cast<uint8_t>(len & 0xff);
    buf[5] = static_cast<uint8_t>((len >> 8) & 0xff);
    if (len > 0)
    {
        std::memcpy(buf.data() + 6, str.data(), len);
    }
    updateW2Checksum(buf.data());
    ofs.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
}

inline void writeW2NotesAndLogs(std::ofstream& ofs,
                                const std::string& notes,
                                const std::vector<std::string>& logLines)
{
    if (!notes.empty())
    {
        writeW2String(ofs, kClassPost, kIdPostNotes, notes);
    }
    for (const auto& line : logLines)
    {
        writeW2String(ofs, kClassPost, kIdPostLog, line);
    }
}

inline std::filesystem::path ensureUniquePath(const std::filesystem::path& basePath)
{
    namespace fs = std::filesystem;
    if (!fs::exists(basePath))
    {
        return basePath;
    }
    fs::path dir = basePath.parent_path();
    std::string stem = basePath.stem().string();
    std::string ext = basePath.extension().string();
    for (int i = 0; i < 1000; ++i)
    {
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "_%03d", i);
        fs::path candidate = dir / (stem + suffix + ext);
        if (!fs::exists(candidate))
        {
            return candidate;
        }
    }
    return basePath;
}

inline double wrapRadPi(double rad)
{
    double r = std::fmod(rad + kPi, 2.0 * kPi);
    if (r < 0.0) r += 2.0 * kPi;
    return r - kPi;
}

inline double eulerRotationDeltaRad(const double e0[3], const double e1[3])
{
    auto buildDcm = [](const double e[3], double c[9])
    {
        const double cr = std::cos(e[0]), sr = std::sin(e[0]);
        const double cp = std::cos(e[1]), sp = std::sin(e[1]);
        const double cy = std::cos(e[2]), sy = std::sin(e[2]);
        c[0] = cy * cp;
        c[1] = cy * sp * sr - sy * cr;
        c[2] = cy * sp * cr + sy * sr;
        c[3] = sy * cp;
        c[4] = sy * sp * sr + cy * cr;
        c[5] = sy * sp * cr - cy * sr;
        c[6] = -sp;
        c[7] = cp * sr;
        c[8] = cp * cr;
    };

    double c0[9], c1[9];
    buildDcm(e0, c0);
    buildDcm(e1, c1);

    // trace(C1^T * C0) = sum_{i,j} C1(i,j) * C0(i,j)
    double tr = 0.0;
    for (int k = 0; k < 9; ++k)
    {
        tr += c1[k] * c0[k];
    }
    double cosHalf = std::sqrt(std::max(0.0, std::min(1.0, (tr + 1.0) * 0.25)));
    return 2.0 * std::acos(cosHalf);
}

inline gnssErrStat computeGnssErrStat(const std::vector<double>& ref0,
                                      const std::vector<double>& ref1,
                                      const std::vector<double>& ref2,
                                      const std::vector<double>& tgt0,
                                      const std::vector<double>& tgt1,
                                      const std::vector<double>& tgt2)
{
    gnssErrStat st{};
    size_t n = ref0.size();
    if (n == 0 || ref1.size() != n || ref2.size() != n ||
        tgt0.size() != n || tgt1.size() != n || tgt2.size() != n)
    {
        return st;
    }

    std::vector<double> err[5];
    for (int k = 0; k < 5; ++k) err[k].reserve(n);

    double sumE[5] = {};
    double sumSq[5] = {};
    double sumAbs[5] = {};
    double peak[5] = {};

    for (size_t i = 0; i < n; ++i)
    {
        double e = tgt0[i] - ref0[i];
        double nn = tgt1[i] - ref1[i];
        double u = tgt2[i] - ref2[i];
        double e2 = std::sqrt(e * e + nn * nn);
        double e3 = std::sqrt(e * e + nn * nn + u * u);
        double vals[5] = {e, nn, u, e2, e3};
        for (int k = 0; k < 5; ++k)
        {
            err[k].push_back(vals[k]);
            sumE[k] += vals[k];
            sumSq[k] += vals[k] * vals[k];
            sumAbs[k] += std::fabs(vals[k]);
            peak[k] = std::max(peak[k], std::fabs(vals[k]));
        }
    }

    double dn = static_cast<double>(n);
    for (int k = 0; k < 5; ++k)
    {
        double mean = sumE[k] / dn;
        double varSum = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            double d = err[k][i] - mean;
            varSum += d * d;
        }
        st.stddev[k] = std::sqrt(varSum / dn);
        st.rmse[k] = std::sqrt(sumSq[k] / dn);
        st.mean[k] = mean;
        st.mae[k] = sumAbs[k] / dn;
        st.peak[k] = peak[k];
    }
    return st;
}

inline insErrStat computeInsErrStat(const std::vector<double>& rErrRad,
                                    const std::vector<double>& pErrRad,
                                    const std::vector<double>& yErrRad,
                                    const std::vector<double>& fErrRad)
{
    insErrStat st{};
    size_t n = rErrRad.size();
    if (n == 0 || pErrRad.size() != n || yErrRad.size() != n || fErrRad.size() != n)
    {
        return st;
    }

    const std::vector<double>* arr[4] = {&rErrRad, &pErrRad, &yErrRad, &fErrRad};
    double dn = static_cast<double>(n);
    for (int k = 0; k < 4; ++k)
    {
        const auto& v = *arr[k];
        double sumE = 0.0, sumSq = 0.0, sumAbs = 0.0, peak = 0.0;
        for (double x : v)
        {
            sumE += x;
            sumSq += x * x;
            sumAbs += std::fabs(x);
            peak = std::max(peak, std::fabs(x));
        }
        double mean = sumE / dn;
        double varSum = 0.0;
        for (double x : v)
        {
            double d = x - mean;
            varSum += d * d;
        }
        st.stddev[k] = std::sqrt(varSum / dn);
        st.rmse[k] = std::sqrt(sumSq / dn);
        st.mean[k] = mean;
        st.mae[k] = sumAbs / dn;
        st.peak[k] = peak;
    }
    return st;
}

} // namespace w2post

#endif // W2_PACKET_WRITER_H__
