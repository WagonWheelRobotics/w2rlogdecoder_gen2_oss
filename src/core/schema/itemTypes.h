#ifndef ITEM_TYPES_H__
#define ITEM_TYPES_H__

#include <string>
#include <unordered_map>

enum class itemType : int
{
    unknown = 0,
    gpsTow = 1,
    utc = 2,
    unixTime = 3,
    local1 = 4,
    local2 = 5,
    local3 = 6,
    local4 = 7,
    gpsWeek = 8,
    fullGps = 9,
    timeOk = 10,
    leapSec = 11,
    leapOk = 12,
    solStatus = 32,
    numSv,
    temp,

    latitude,
    longitude,
    hae,
    msl,
    geoid,

    eSd,
    nSd,
    uSd,
    hAcc,
    vAcc,
    acc3d,
    ve,
    vn,
    vu,
    vd,
    gSpd,
    veSd,
    vnSd,
    vuSd,
    sAcc,
    baseline,
    baselineAcc,
    heading,
    headingAcc,
    hdgMot,
    hdgMotAcc,

    vecN,
    vecE,
    vecD,
    vecNAcc,
    vecEAcc,
    vecDAcc,

    ecefX,
    ecefY,
    ecefZ,

    ecefVx,
    ecefVy,
    ecefVz,

    gyroXD,
    gyroYD,
    gyroZD,
    accXG,
    accYG,
    accZG,

    dangXR,
    dangYR,
    dangZR,
    dvelXM,
    dvelYM,
    dvelZM,

    magX,
    magY,
    magZ,

    roll,
    pitch,
    yaw,

    brXD,
    brYD,
    brZD,

    gnssRaw,
    gnssNav,

    covHh,
    covPp,
    covHp,

    covLatLat,
    covLonLon,
    covHgtHgt,

    covVeVe,
    covVnVn,
    covVuVu,

    maskDuration,
    text
};

inline itemType itemTypeFromString(const std::string& name)
{
    static const std::unordered_map<std::string, itemType> table = {
        {"UNKNOWN", itemType::unknown},
        {"GPSTOW", itemType::gpsTow},
        {"UTC", itemType::utc},
        {"UNIX", itemType::unixTime},
        {"LOCAL1", itemType::local1},
        {"LOCAL2", itemType::local2},
        {"LOCAL3", itemType::local3},
        {"LOCAL4", itemType::local4},
        {"GPSWEEK", itemType::gpsWeek},
        {"FULLGPS", itemType::fullGps},
        {"TIMEOK", itemType::timeOk},
        {"LEAPSEC", itemType::leapSec},
        {"LEAPOK", itemType::leapOk},
        {"SOLSTATUS", itemType::solStatus},
        {"NUMSV", itemType::numSv},
        {"TEMP", itemType::temp},
        {"LATITUDE", itemType::latitude},
        {"LONGITUDE", itemType::longitude},
        {"HAE", itemType::hae},
        {"MSL", itemType::msl},
        {"GEOID", itemType::geoid},
        {"E_SD", itemType::eSd},
        {"N_SD", itemType::nSd},
        {"U_SD", itemType::uSd},
        {"HACC", itemType::hAcc},
        {"VACC", itemType::vAcc},
        {"ACC3D", itemType::acc3d},
        {"VE", itemType::ve},
        {"VN", itemType::vn},
        {"VU", itemType::vu},
        {"VD", itemType::vd},
        {"GSPD", itemType::gSpd},
        {"VE_SD", itemType::veSd},
        {"VN_SD", itemType::vnSd},
        {"VU_SD", itemType::vuSd},
        {"SACC", itemType::sAcc},
        {"BASELINE", itemType::baseline},
        {"BASELINEACC", itemType::baselineAcc},
        {"HEADING", itemType::heading},
        {"HEADINGACC", itemType::headingAcc},
        {"HDGMOT", itemType::hdgMot},
        {"HDGMOTACC", itemType::hdgMotAcc},
        {"VECN", itemType::vecN},
        {"VECE", itemType::vecE},
        {"VECD", itemType::vecD},
        {"VECNACC", itemType::vecNAcc},
        {"VECEACC", itemType::vecEAcc},
        {"VECDACC", itemType::vecDAcc},
        {"ECEFX", itemType::ecefX},
        {"ECEFY", itemType::ecefY},
        {"ECEFZ", itemType::ecefZ},
        {"ECEFVX", itemType::ecefVx},
        {"ECEFVY", itemType::ecefVy},
        {"ECEFVZ", itemType::ecefVz},
        {"GYROX_D", itemType::gyroXD},
        {"GYROY_D", itemType::gyroYD},
        {"GYROZ_D", itemType::gyroZD},
        {"ACCX_G", itemType::accXG},
        {"ACCY_G", itemType::accYG},
        {"ACCZ_G", itemType::accZG},
        {"DANGX_R", itemType::dangXR},
        {"DANGY_R", itemType::dangYR},
        {"DANGZ_R", itemType::dangZR},
        {"DVELX_M", itemType::dvelXM},
        {"DVELY_M", itemType::dvelYM},
        {"DVELZ_M", itemType::dvelZM},
        {"MAGX", itemType::magX},
        {"MAGY", itemType::magY},
        {"MAGZ", itemType::magZ},
        {"ROLL", itemType::roll},
        {"PITCH", itemType::pitch},
        {"YAW", itemType::yaw},
        {"BRX_D", itemType::brXD},
        {"BRY_D", itemType::brYD},
        {"BRZ_D", itemType::brZD},
        {"GNSSRAW", itemType::gnssRaw},
        {"GNSSNAV", itemType::gnssNav},
        {"COVHH", itemType::covHh},
        {"COVPP", itemType::covPp},
        {"COVHP", itemType::covHp},
        {"COVLATLAT", itemType::covLatLat},
        {"COVLONLON", itemType::covLonLon},
        {"COVHGTHGT", itemType::covHgtHgt},
        {"COVVEVE", itemType::covVeVe},
        {"COVVNVN", itemType::covVnVn},
        {"COVVUVU", itemType::covVuVu},
        {"MASKDURATION", itemType::maskDuration},
        {"TEXT", itemType::text}
    };
    auto it = table.find(name);
    if (it != table.end())
    {
        return it->second;
    }
    return itemType::unknown;
}

inline std::string defaultTimeDomainForItem(itemType item)
{
    switch (item)
    {
    case itemType::gpsTow:   return "GPS";
    case itemType::utc:      return "UTC";
    case itemType::unixTime: return "UNIX";
    case itemType::local1:   return "LOCAL1";
    case itemType::local2:   return "LOCAL2";
    case itemType::local3:   return "LOCAL3";
    case itemType::local4:   return "LOCAL4";
    default:                 return "";
    }
}

inline bool isTimeDomainItem(itemType item)
{
    return item == itemType::gpsTow ||
           item == itemType::utc ||
           item == itemType::unixTime ||
           item == itemType::local1 ||
           item == itemType::local2 ||
           item == itemType::local3 ||
           item == itemType::local4;
}

#endif // ITEM_TYPES_H__
