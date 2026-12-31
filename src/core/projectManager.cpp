#include "projectManager.h"

#include <fstream>
#include "decoders/mpx.h"

using json = nlohmann::json;

bool projectManager::saveToFile(const std::string& filePath, const projectState& state)
{
    json root;
    root["version"] = 2;

    json jFiles = json::array();
    for (const auto& f : state.files)
    {
        jFiles.push_back({
            {"path", f.path},
            {"decoderMask", f.decoderMask}
        });
    }
    root["files"] = jFiles;
    root["timeMaskPath"] = state.timeMaskPath;
    root["timeSync"] = state.timeSync.is_null() ? json::object() : state.timeSync;

    json jPlots = json::array();
    for (const auto& p : state.plots)
    {
        json jp;
        jp["title"] = p.title;
        jp["timeDomain"] = p.timeDomain;
        jp["autoSync"] = p.autoSync;
        if (p.hasXRange)
        {
            jp["xRange"] = {p.xMin, p.xMax};
        }
        if (p.hasYLeftRange)
        {
            jp["yLeftRange"] = {p.yLeftMin, p.yLeftMax};
        }
        json jSeries = json::array();
        for (const auto& s : p.series)
        {
            jSeries.push_back({
                {"file", s.file},
                {"packetKey", s.packetKey},
                {"column", s.column},
                {"yAxis", s.yAxis}
            });
        }
        jp["series"] = jSeries;
        jPlots.push_back(jp);
    }
    root["plots"] = jPlots;

    std::ofstream ofs(filePath);
    if (!ofs.is_open())
    {
        return false;
    }
    ofs << root.dump(2) << "\n";
    return true;
}

bool projectManager::loadFromFile(const std::string& filePath, projectState& outState)
{
    outState = projectState{};
    std::ifstream ifs(filePath);
    if (!ifs.is_open())
    {
        return false;
    }

    try
    {
        json root = json::parse(ifs, nullptr, true, true);
        outState.version = root.value("version", 2);
        outState.timeMaskPath = root.value("timeMaskPath", "");
        if (root.contains("timeSync"))
        {
            outState.timeSync = root["timeSync"];
        }
        if (root.contains("files") && root["files"].is_array())
        {
            for (const auto& jf : root["files"])
            {
                projectFileSpec fs;
                fs.path = jf.value("path", "");
                fs.decoderMask = jf.value("decoderMask", mpx::defaultMask());
                if (!fs.path.empty())
                {
                    outState.files.push_back(fs);
                }
            }
        }
        if (root.contains("plots") && root["plots"].is_array())
        {
            for (const auto& jp : root["plots"])
            {
                projectPlotSpec ps;
                ps.title = jp.value("title", "Plot");
                ps.timeDomain = jp.value("timeDomain", "GPS");
                ps.autoSync = jp.value("autoSync", false);
                if (jp.contains("xRange") && jp["xRange"].is_array() && jp["xRange"].size() == 2)
                {
                    ps.xMin = jp["xRange"][0].get<double>();
                    ps.xMax = jp["xRange"][1].get<double>();
                    ps.hasXRange = true;
                }
                if (jp.contains("yLeftRange") && jp["yLeftRange"].is_array() && jp["yLeftRange"].size() == 2)
                {
                    ps.yLeftMin = jp["yLeftRange"][0].get<double>();
                    ps.yLeftMax = jp["yLeftRange"][1].get<double>();
                    ps.hasYLeftRange = true;
                }
                if (jp.contains("series") && jp["series"].is_array())
                {
                    for (const auto& js : jp["series"])
                    {
                        projectPlotSeriesSpec ss;
                        ss.file = js.value("file", "");
                        ss.packetKey = js.value("packetKey", "");
                        ss.column = js.value("column", "");
                        ss.yAxis = js.value("yAxis", "left");
                        ps.series.push_back(ss);
                    }
                }
                outState.plots.push_back(ps);
            }
        }
    }
    catch (...)
    {
        return false;
    }
    return true;
}
