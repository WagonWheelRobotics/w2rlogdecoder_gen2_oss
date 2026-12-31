#ifndef PLUGIN_API_H__
#define PLUGIN_API_H__

#include <cstddef>
#include <cstdint>

#define LOGDECODER_PLUGIN_API_VERSION 1u

#ifdef _WIN32
    #ifdef LOGDECODER_PLUGIN_EXPORT
        #define LOGDECODER_PLUGIN_API __declspec(dllexport)
    #else
        #define LOGDECODER_PLUGIN_API __declspec(dllimport)
    #endif
#else
    #define LOGDECODER_PLUGIN_API __attribute__((visibility("default")))
#endif

struct pluginInputSlot
{
    const char* slotName;
    bool required;
    const int* requiredItems;
    size_t requiredItemCount;
};

class hostContext
{
public:
    virtual ~hostContext() = default;

    virtual bool hasSlot(const char* slotName) const = 0;
    virtual size_t getSlotSampleCount(const char* slotName) const = 0;
    virtual bool getSlotTime(const char* slotName, double* outBuf, size_t maxCount, size_t* outCount) const = 0;
    virtual bool getSlotColumn(const char* slotName, int itemTypeId, double* outBuf, size_t maxCount, size_t* outCount) const = 0;
    virtual const char* getSlotFilePath(const char* slotName) const = 0;

    virtual void reportProgress(int64_t pos, int64_t total) = 0;
    virtual bool isCancelled() const = 0;
    virtual void log(int level, const char* msg) = 0;
    virtual void addOutputFile(const char* filePath) = 0;
    virtual void addPlot(const char* plotSpecJson) = 0;
};

class taskPluginBase
{
public:
    virtual ~taskPluginBase() = default;

    virtual const char* name() const = 0;
    virtual const char* description() const = 0;
    virtual size_t inputSlotCount() const = 0;
    virtual pluginInputSlot inputSlot(size_t index) const = 0;
    virtual const char* defaultParamsJson() const = 0;

    virtual int run(hostContext* ctx, const char* paramsJson) = 0;
};

typedef uint32_t (*fnPluginApiVersion)();
typedef taskPluginBase* (*fnCreatePlugin)();
typedef void (*fnDestroyPlugin)(taskPluginBase*);

#endif // PLUGIN_API_H__
