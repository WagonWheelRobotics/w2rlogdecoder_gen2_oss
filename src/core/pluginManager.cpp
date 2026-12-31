#include "pluginManager.h"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

pluginManager::pluginManager() = default;

pluginManager::~pluginManager()
{
    unloadAll();
}

void pluginManager::unloadAll()
{
    plugins_.clear();
}

size_t pluginManager::loadFromDirectory(const std::string& dirPath, std::vector<std::string>* errors)
{
    unloadAll();
    std::error_code ec;
    if (!fs::exists(dirPath, ec))
    {
        return 0;
    }

#ifdef _WIN32
    const std::string targetExt = ".dll";
#else
    const std::string targetExt = ".so";
#endif

    for (const auto& entry : fs::directory_iterator(dirPath, ec))
    {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != targetExt) continue;

        auto lp = std::make_unique<loadedPlugin>();
        lp->filePath = entry.path().string();
        lp->library = std::make_unique<wxDynamicLibrary>();

        if (!lp->library->Load(lp->filePath, wxDL_NOW))
        {
            if (errors) errors->push_back("Failed to load plugin library: " + lp->filePath);
            continue;
        }

        auto verFn = reinterpret_cast<fnPluginApiVersion>(lp->library->GetSymbol("logdecoderPluginApiVersion"));
        auto createFn = reinterpret_cast<fnCreatePlugin>(lp->library->GetSymbol("createLogdecoderPlugin"));
        auto destroyFn = reinterpret_cast<fnDestroyPlugin>(lp->library->GetSymbol("destroyLogdecoderPlugin"));

        if (!verFn || !createFn || !destroyFn)
        {
            if (errors) errors->push_back("Missing plugin entry points in: " + lp->filePath);
            continue;
        }

        if (verFn() != LOGDECODER_PLUGIN_API_VERSION)
        {
            if (errors) errors->push_back("Incompatible plugin API version in: " + lp->filePath);
            continue;
        }

        lp->instance = createFn();
        lp->destroyFn = destroyFn;
        if (!lp->instance)
        {
            if (errors) errors->push_back("createLogdecoderPlugin returned null in: " + lp->filePath);
            continue;
        }

        plugins_.push_back(std::move(lp));
    }

    return plugins_.size();
}
