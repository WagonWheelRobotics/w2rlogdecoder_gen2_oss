#include "packetRepository.h"

#include <algorithm>

uint64_t packetStream::totalRows() const
{
    if (!rowPrefixSum.empty())
    {
        return rowPrefixSum.back();
    }
    return entries.size();
}

void packetStream::rebuildRowIndex()
{
    rowPrefixSum.clear();
    rowPrefixSum.reserve(entries.size() + 1);
    uint64_t acc = 0;
    rowPrefixSum.push_back(0);
    for (const auto& e : entries)
    {
        uint32_t r = (e.repeatRows > 0) ? e.repeatRows : 1;
        acc += r;
        rowPrefixSum.push_back(acc);
    }
}

bool packetStream::mapRowToPacket(uint64_t rowIndex, size_t& outPacketIdx, int& outRecIdx) const
{
    if (entries.empty())
    {
        return false;
    }
    if (rowPrefixSum.size() != entries.size() + 1)
    {
        if (rowIndex >= entries.size())
        {
            return false;
        }
        outPacketIdx = static_cast<size_t>(rowIndex);
        outRecIdx = 0;
        return true;
    }
    if (rowIndex >= rowPrefixSum.back())
    {
        return false;
    }
    auto it = std::upper_bound(rowPrefixSum.begin(), rowPrefixSum.end(), rowIndex);
    size_t pktIdx = static_cast<size_t>(std::distance(rowPrefixSum.begin(), it) - 1);
    outPacketIdx = pktIdx;
    outRecIdx = static_cast<int>(rowIndex - rowPrefixSum[pktIdx]);
    return true;
}

logFileData::logFileData()
    : decoderMask_(0)
{
}

logFileData::~logFileData() = default;

bool logFileData::openFile(const std::string& path, uint32_t decoderMask)
{
    filePath_ = path;
    decoderMask_ = decoderMask;
    streams_.clear();
    return file_.open(path);
}

std::shared_ptr<packetStream> logFileData::findStream(const std::string& key) const
{
    auto it = streams_.find(key);
    if (it != streams_.end())
    {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<packetStream> logFileData::getOrCreateStream(const std::string& key,
                                                             const std::string& protocol,
                                                             int devId,
                                                             int classId,
                                                             int packetId,
                                                             const packetDef* schema)
{
    auto it = streams_.find(key);
    if (it != streams_.end())
    {
        return it->second;
    }
    auto st = std::make_shared<packetStream>();
    st->key = key;
    st->protocol = protocol;
    st->deviceId = devId;
    st->classId = classId;
    st->packetId = packetId;
    st->schema = schema;
    streams_[key] = st;
    return st;
}

void logFileData::finalizeIndices()
{
    for (auto& kv : streams_)
    {
        kv.second->rebuildRowIndex();
    }
}
