#ifndef PROJECT_MANAGER_H__
#define PROJECT_MANAGER_H__

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

struct projectFileSpec
{
    std::string path;
    uint32_t decoderMask = 0;
};

struct projectPlotSeriesSpec
{
    std::string file;
    std::string packetKey;
    std::string column;
    std::string yAxis = "left";
};

struct projectPlotSpec
{
    std::string title;
    std::string timeDomain;
    bool autoSync = false;
    double xMin = 0.0;
    double xMax = 0.0;
    bool hasXRange = false;
    double yLeftMin = 0.0;
    double yLeftMax = 0.0;
    bool hasYLeftRange = false;
    std::vector<projectPlotSeriesSpec> series;
};

struct projectState
{
    int version = 2;
    std::vector<projectFileSpec> files;
    std::string timeMaskPath;
    nlohmann::json timeSync;
    std::vector<projectPlotSpec> plots;
};

class projectManager
{
public:
    static bool saveToFile(const std::string& filePath, const projectState& state);
    static bool loadFromFile(const std::string& filePath, projectState& outState);
};

#endif // PROJECT_MANAGER_H__
