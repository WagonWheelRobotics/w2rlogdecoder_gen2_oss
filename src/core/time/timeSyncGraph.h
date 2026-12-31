#ifndef TIME_SYNC_GRAPH_H__
#define TIME_SYNC_GRAPH_H__

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "packetRepository.h"
#include "w2r_post_sync.h"

struct timeSyncEdge
{
    std::string localDomain;
    std::string globalDomain;
    std::string packetKey;
    bool enabled = true;
    double manualOffset = 0.0; // Added when converting local -> global
    size_t sampleCount = 0;
    size_t inlierCount = 0;
    size_t outlierCount = 0;
    std::shared_ptr<w2r::post_sync> model;
};

struct timeSyncOverride
{
    std::string localDomain;
    std::string globalDomain;
    std::string packetKey;
    bool enabled = true;
    double manualOffset = 0.0;
};

class timeSyncGraph
{
public:
    timeSyncGraph();

    void clear();

    const std::string& targetDomain() const { return targetDomain_; }
    void setTargetDomain(const std::string& domain) { targetDomain_ = domain; }

    using syncProgressCallback = std::function<void(const std::string& message, int percent)>;

    void buildFromLogs(const std::vector<std::shared_ptr<logFileData>>& logs,
                       syncProgressCallback progressCb = nullptr);
    void applyToLogs(const std::vector<std::shared_ptr<logFileData>>& logs,
                     syncProgressCallback progressCb = nullptr) const;

    // Add an explicit edge (useful for unit tests or synthetic domains)
    void addEdge(const timeSyncEdge& edge);

    bool convert(const std::string& fromDomain,
                 const std::string& toDomain,
                 double inTime,
                 double& outTime,
                 uint16_t* inOutWeek = nullptr) const;

    std::vector<timeSyncEdge>& edges() { return edges_; }
    const std::vector<timeSyncEdge>& edges() const { return edges_; }
    std::vector<std::string> domains() const;

    nlohmann::json toJson() const;
    void applyOverridesFromJson(const nlohmann::json& j);

private:
    std::string targetDomain_;
    std::vector<timeSyncEdge> edges_;
    std::set<std::string> domains_;
    std::vector<timeSyncOverride> savedOverrides_;
};

#endif // TIME_SYNC_GRAPH_H__
