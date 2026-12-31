#include "timeMask.h"

#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

timeMask::timeMask() = default;

int timeMask::load(const std::string& filePath)
{
    intervals_.clear();
    filePath_.clear();

    std::ifstream ifs(filePath);
    if (!ifs.is_open())
    {
        return 0;
    }

    try
    {
        json j = json::parse(ifs, nullptr, true, true);
        if (j.contains("mask") && j["mask"].is_array())
        {
            for (const auto& pair : j["mask"])
            {
                if (pair.is_array() && pair.size() >= 2 &&
                    pair[0].is_number() && pair[1].is_number())
                {
                    timeMaskInterval iv;
                    iv.start = pair[0].get<double>();
                    iv.duration = pair[1].get<double>();
                    intervals_.push_back(iv);
                }
            }
        }
    }
    catch (...)
    {
        return 0;
    }

    if (!intervals_.empty())
    {
        filePath_ = filePath;
    }
    return static_cast<int>(intervals_.size());
}

int timeMask::save(const std::string& filePath)
{
    if (intervals_.empty())
    {
        return 0;
    }

    json j;
    json arr = json::array();
    for (const auto& iv : intervals_)
    {
        arr.push_back({iv.start, iv.duration});
    }
    j["mask"] = arr;

    std::ofstream ofs(filePath);
    if (!ofs.is_open())
    {
        return 0;
    }
    ofs << j.dump(4) << "\n";
    filePath_ = filePath;
    return static_cast<int>(intervals_.size());
}

void timeMask::clear()
{
    intervals_.clear();
    filePath_.clear();
}

bool timeMask::isMasked(double t) const
{
    for (const auto& iv : intervals_)
    {
        if (t >= iv.start && t <= iv.end())
        {
            return true;
        }
    }
    return false;
}

void timeMask::setIntervals(const std::vector<timeMaskInterval>& intervals)
{
    intervals_ = intervals;
    filePath_.clear();
}
