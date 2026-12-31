#ifndef PLUGIN_MANAGER_H__
#define PLUGIN_MANAGER_H__

#include <memory>
#include <string>
#include <vector>

#include <wx/dynlib.h>
#include "pluginApi.h"

struct loadedPlugin
{
    std::string filePath;
    std::unique_ptr<wxDynamicLibrary> library;
    taskPluginBase* instance = nullptr;
    fnDestroyPlugin destroyFn = nullptr;

    ~loadedPlugin()
    {
        if (instance && destroyFn)
        {
            destroyFn(instance);
            instance = nullptr;
        }
    }
};

class pluginManager
{
public:
    pluginManager();
    ~pluginManager();

    void unloadAll();
    size_t loadFromDirectory(const std::string& dirPath, std::vector<std::string>* errors = nullptr);

    const std::vector<std::unique_ptr<loadedPlugin>>& plugins() const { return plugins_; }

private:
    std::vector<std::unique_ptr<loadedPlugin>> plugins_;
};

#endif // PLUGIN_MANAGER_H__
