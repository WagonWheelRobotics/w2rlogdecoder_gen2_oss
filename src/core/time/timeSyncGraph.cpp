#include "timeSyncGraph.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <queue>
#include <unordered_map>
#include <unordered_set>

#include "schema/packetSchema.h"

namespace
{

int domainPriority(const std::string& dom)
{
    if (dom == "GPS")  return 100;
    if (dom == "UTC")  return 90;
    if (dom == "UNIX") return 80;
    if (dom == "LOCAL1") return 50;
    if (dom == "LOCAL2") return 40;
    if (dom == "LOCAL3") return 30;
    if (dom == "LOCAL4") return 20;
    return 10;
}

} // namespace

timeSyncGraph::timeSyncGraph()
    : targetDomain_("GPS")
{
}

void timeSyncGraph::clear()
{
    edges_.clear();
    domains_.clear();
}

void timeSyncGraph::addEdge(const timeSyncEdge& edge)
{
    edges_.push_back(edge);
    domains_.insert(edge.localDomain);
    domains_.insert(edge.globalDomain);
}

std::vector<std::string> timeSyncGraph::domains() const
{
    std::vector<std::string> out(domains_.begin(), domains_.end());
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b)
    {
        int pa = domainPriority(a);
        int pb = domainPriority(b);
        if (pa != pb) return pa > pb;
        return a < b;
    });
    return out;
}

void timeSyncGraph::buildFromLogs(const std::vector<std::shared_ptr<logFileData>>& logs,
                                  syncProgressCallback progressCb)
{
    edges_.clear();
    domains_.clear();

    size_t totalStreams = 0;
    for (const auto& log : logs)
    {
        if (log && log->file().isOpen()) totalStreams += log->streams().size();
    }
    size_t doneStreams = 0;

    for (const auto& log : logs)
    {
        if (!log || !log->file().isOpen())
        {
            continue;
        }
        const uint8_t* fileBuf = log->file().data();

        for (const auto& kv : log->streams())
        {
            ++doneStreams;
            const auto& stream = kv.second;
            if (!stream || !stream->schema || stream->entries.empty())
            {
                continue;
            }
            const packetDef& def = *stream->schema;

            // Find all distinct clock-domain columns in this packet
            std::vector<std::pair<std::string, int>> timeCols;
            int weekCol = def.lookupItem(itemType::gpsWeek);
            int timeOkCol = def.lookupItem(itemType::timeOk);

            for (int c = 0; c < static_cast<int>(def.columns.size()); ++c)
            {
                const auto& cm = def.columns[c];
                if (!cm.timeDomain.empty())
                {
                    domains_.insert(cm.timeDomain);
                    bool already = false;
                    for (const auto& tc : timeCols)
                    {
                        if (tc.first == cm.timeDomain)
                        {
                            already = true;
                            break;
                        }
                    }
                    if (!already)
                    {
                        timeCols.emplace_back(cm.timeDomain, c);
                    }
                }
            }

            if (timeCols.size() < 2)
            {
                continue;
            }

            // Build an edge for each pair of distinct clock domains present in the same packet
            for (size_t a = 0; a < timeCols.size(); ++a)
            {
                for (size_t b = a + 1; b < timeCols.size(); ++b)
                {
                    // Higher priority domain becomes "global", lower becomes "local"
                    auto domA = timeCols[a];
                    auto domB = timeCols[b];
                    if (domainPriority(domA.first) > domainPriority(domB.first))
                    {
                        std::swap(domA, domB);
                    }
                    // domA = local, domB = global

                    std::list<w2r::post_sync_t> samples;
                    decodedRow row;
                    const size_t step = std::max<size_t>(1, stream->entries.size() / 5000);
                    for (size_t i = 0; i < stream->entries.size(); i += step)
                    {
                        const auto& e = stream->entries[i];
                        if (!packetSchemaDecoder::decodeRow(def, fileBuf + e.fileOffset, e.length, 0, row, false))
                        {
                            continue;
                        }
                        if (timeOkCol >= 0 && timeOkCol < static_cast<int>(row.values.size()))
                        {
                            if (row.values[timeOkCol].number == 0.0)
                            {
                                continue;
                            }
                        }
                        double tLocal = row.values[domA.second].number;
                        double tGlobal = row.values[domB.second].number;
                        if (!std::isfinite(tLocal) || !std::isfinite(tGlobal))
                        {
                            continue;
                        }

                        uint16_t wk = 1; // Default reference week=1 for non-GPS domain pairs
                        if (domB.first == "GPS" && weekCol >= 0 && weekCol < static_cast<int>(row.values.size()))
                        {
                            int w = static_cast<int>(row.values[weekCol].number);
                            if (w > 0 && w < 65535)
                            {
                                wk = static_cast<uint16_t>(w);
                            }
                        }

                        w2r::post_sync_t pt;
                        pt.time = tLocal;
                        pt.tow = tGlobal;
                        pt.week = wk;
                        samples.push_back(pt);
                    }

                    if (samples.size() < 2)
                    {
                        continue;
                    }

                    auto model = std::make_shared<w2r::post_sync>();
                    model->fit(samples);
                    if (!model->check())
                    {
                        continue;
                    }

                    timeSyncEdge edge;
                    edge.localDomain = domA.first;
                    edge.globalDomain = domB.first;
                    edge.packetKey = stream->key;
                    edge.sampleCount = samples.size();
                    edge.inlierCount = model->inlierCount();
                    edge.outlierCount = (edge.sampleCount >= edge.inlierCount)
                                            ? (edge.sampleCount - edge.inlierCount)
                                            : 0;
                    edge.model = model;
                    edge.enabled = true;
                    edge.manualOffset = 0.0;

                    // Re-apply any saved override matching this edge
                    for (const auto& ov : savedOverrides_)
                    {
                        if (ov.localDomain == edge.localDomain &&
                            ov.globalDomain == edge.globalDomain &&
                            (ov.packetKey.empty() || ov.packetKey == edge.packetKey))
                        {
                            edge.enabled = ov.enabled;
                            edge.manualOffset = ov.manualOffset;
                        }
                    }

                    if (progressCb)
                    {
                        int pct = (totalStreams > 0) ? static_cast<int>((doneStreams * 50) / totalStreams) : 50;
                        std::string msg = "Sync edge: " + edge.localDomain + " -> " + edge.globalDomain +
                                          " (" + edge.packetKey + "): " +
                                          std::to_string(edge.sampleCount) + " samples, " +
                                          std::to_string(edge.inlierCount) + " inliers, " +
                                          std::to_string(edge.outlierCount) + " outliers";
                        progressCb(msg, pct);
                    }

                    edges_.push_back(std::move(edge));
                }
            }
        }
    }
}

bool timeSyncGraph::convert(const std::string& fromDomain,
                            const std::string& toDomain,
                            double inTime,
                            double& outTime,
                            uint16_t* inOutWeek) const
{
    if (fromDomain.empty() || toDomain.empty())
    {
        return false;
    }
    if (fromDomain == toDomain)
    {
        outTime = inTime;
        return true;
    }

    struct stepRef
    {
        std::string prevDomain;
        size_t edgeIdx = 0;
        bool forward = true; // true: local -> global, false: global -> local
    };

    // BFS shortest hop path over enabled edges
    std::queue<std::string> q;
    std::unordered_set<std::string> visited;
    std::unordered_map<std::string, stepRef> parent;

    q.push(fromDomain);
    visited.insert(fromDomain);

    bool found = false;
    while (!q.empty())
    {
        std::string cur = q.front();
        q.pop();
        if (cur == toDomain)
        {
            found = true;
            break;
        }
        for (size_t i = 0; i < edges_.size(); ++i)
        {
            const auto& e = edges_[i];
            if (!e.enabled || !e.model || !e.model->check())
            {
                continue;
            }
            if (e.localDomain == cur && visited.find(e.globalDomain) == visited.end())
            {
                visited.insert(e.globalDomain);
                parent[e.globalDomain] = {cur, i, true};
                q.push(e.globalDomain);
            }
            else if (e.globalDomain == cur && visited.find(e.localDomain) == visited.end())
            {
                visited.insert(e.localDomain);
                parent[e.localDomain] = {cur, i, false};
                q.push(e.localDomain);
            }
        }
    }

    if (!found)
    {
        return false;
    }

    // Reconstruct path
    std::vector<stepRef> path;
    std::string cur = toDomain;
    while (cur != fromDomain)
    {
        auto it = parent.find(cur);
        if (it == parent.end())
        {
            return false;
        }
        path.push_back(it->second);
        cur = it->second.prevDomain;
    }
    std::reverse(path.begin(), path.end());

    double t = inTime;
    uint16_t wk = inOutWeek ? *inOutWeek : 0;

    for (const auto& step : path)
    {
        const auto& e = edges_[step.edgeIdx];
        if (step.forward)
        {
            if (e.globalDomain == "GPS")
            {
                t = e.model->local_to_global(t, wk) + e.manualOffset;
            }
            else
            {
                t = e.model->local_to_global(t) + e.manualOffset;
            }
        }
        else
        {
            uint16_t wkTmp = (e.globalDomain == "GPS") ? wk : 1;
            t = e.model->global_to_local(t - e.manualOffset, wkTmp);
        }
    }

    if (inOutWeek)
    {
        *inOutWeek = wk;
    }
    outTime = t;
    return true;
}

void timeSyncGraph::applyToLogs(const std::vector<std::shared_ptr<logFileData>>& logs,
                                syncProgressCallback progressCb) const
{
    size_t totalStreams = 0;
    for (const auto& log : logs)
    {
        if (log && log->file().isOpen()) totalStreams += log->streams().size();
    }
    size_t doneStreams = 0;

    for (const auto& log : logs)
    {
        if (!log || !log->file().isOpen())
        {
            continue;
        }
        const uint8_t* fileBuf = log->file().data();

        for (auto& kv : log->streams())
        {
            ++doneStreams;
            auto& stream = kv.second;
            if (!stream || !stream->schema)
            {
                continue;
            }
            if (progressCb && (doneStreams == totalStreams || (doneStreams % 4 == 0)))
            {
                int pct = 50 + ((totalStreams > 0) ? static_cast<int>((doneStreams * 50) / totalStreams) : 50);
                progressCb("Applying time sync: " + stream->key, pct);
            }
            const packetDef& def = *stream->schema;

            // Choose best time column: exact targetDomain first, else highest priority domain
            int chosenCol = -1;
            std::string chosenDomain;
            int bestPrio = -1;
            for (int c = 0; c < static_cast<int>(def.columns.size()); ++c)
            {
                const auto& cm = def.columns[c];
                if (cm.timeDomain.empty())
                {
                    continue;
                }
                if (cm.timeDomain == targetDomain_)
                {
                    chosenCol = c;
                    chosenDomain = cm.timeDomain;
                    break;
                }
                int pr = domainPriority(cm.timeDomain);
                if (pr > bestPrio)
                {
                    bestPrio = pr;
                    chosenCol = c;
                    chosenDomain = cm.timeDomain;
                }
            }

            if (chosenCol < 0)
            {
                continue;
            }

            stream->nativeTimeDomain = chosenDomain;
            int weekCol = def.lookupItem(itemType::gpsWeek);

            // Check if conversion to targetDomain_ is available
            double probeOut = 0.0;
            bool canConvert = convert(chosenDomain, targetDomain_, 0.0, probeOut);
            stream->syncedTimeDomain = canConvert ? targetDomain_ : chosenDomain;

            decodedRow row;
            for (auto& e : stream->entries)
            {
                if (!packetSchemaDecoder::decodeRow(def, fileBuf + e.fileOffset, e.length, 0, row, false))
                {
                    e.hasSyncedTime = false;
                    continue;
                }
                if (chosenCol >= static_cast<int>(row.values.size()))
                {
                    e.hasSyncedTime = false;
                    continue;
                }
                double rawT = row.values[chosenCol].number;
                if (!std::isfinite(rawT))
                {
                    e.hasSyncedTime = false;
                    continue;
                }
                uint16_t wk = 0;
                if (weekCol >= 0 && weekCol < static_cast<int>(row.values.size()))
                {
                    int w = static_cast<int>(row.values[weekCol].number);
                    if (w > 0 && w < 65535) wk = static_cast<uint16_t>(w);
                }
                double syncedT = rawT;
                if (canConvert && chosenDomain != targetDomain_)
                {
                    convert(chosenDomain, targetDomain_, rawT, syncedT, &wk);
                }
                e.syncedTime = syncedT;
                e.hasSyncedTime = true;
            }
        }
    }
}

nlohmann::json timeSyncGraph::toJson() const
{
    nlohmann::json j;
    j["targetDomain"] = targetDomain_;
    nlohmann::json overrides = nlohmann::json::array();
    for (const auto& e : edges_)
    {
        if (!e.enabled || std::fabs(e.manualOffset) > 1e-12)
        {
            overrides.push_back({
                {"localDomain", e.localDomain},
                {"globalDomain", e.globalDomain},
                {"packetKey", e.packetKey},
                {"enabled", e.enabled},
                {"manualOffset", e.manualOffset}
            });
        }
    }
    j["overrides"] = overrides;
    return j;
}

void timeSyncGraph::applyOverridesFromJson(const nlohmann::json& j)
{
    if (j.contains("targetDomain") && j["targetDomain"].is_string())
    {
        targetDomain_ = j["targetDomain"].get<std::string>();
    }
    savedOverrides_.clear();
    if (j.contains("overrides") && j["overrides"].is_array())
    {
        for (const auto& ov : j["overrides"])
        {
            timeSyncOverride o;
            o.localDomain = ov.value("localDomain", "");
            o.globalDomain = ov.value("globalDomain", "");
            o.packetKey = ov.value("packetKey", "");
            o.enabled = ov.value("enabled", true);
            o.manualOffset = ov.value("manualOffset", 0.0);
            savedOverrides_.push_back(o);
        }
    }
    for (auto& e : edges_)
    {
        for (const auto& ov : savedOverrides_)
        {
            if (ov.localDomain == e.localDomain &&
                ov.globalDomain == e.globalDomain &&
                (ov.packetKey.empty() || ov.packetKey == e.packetKey))
            {
                e.enabled = ov.enabled;
                e.manualOffset = ov.manualOffset;
            }
        }
    }
}
