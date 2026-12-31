#ifndef PACKET_REPOSITORY_H__
#define PACKET_REPOSITORY_H__

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "mappedFile.h"
#include "schema/packetSchema.h"

struct packetEntry
{
    uint64_t fileOffset = 0;
    uint16_t length = 0;
    double syncedTime = 0.0;
    bool hasSyncedTime = false;
    uint32_t repeatRows = 1;
};

struct packetStream
{
    std::string key;       // <PROTO>/<devId>/<PACKET_NAME or class-id>
    std::string protocol;
    int deviceId = 0;
    int classId = 0;
    int packetId = 0;
    const packetDef* schema = nullptr; // nullptr for raw/unknown packets

    std::string nativeTimeDomain;
    std::string syncedTimeDomain;
    int maxPacketLength = 0;

    std::vector<packetEntry> entries;
    std::vector<uint64_t> rowPrefixSum; // size == entries.size() + 1

    uint64_t totalRows() const;
    void rebuildRowIndex();
    bool mapRowToPacket(uint64_t rowIndex, size_t& outPacketIdx, int& outRecIdx) const;
};

class logFileData
{
public:
    logFileData();
    ~logFileData();

    bool openFile(const std::string& path, uint32_t decoderMask);
    const std::string& filePath() const { return filePath_; }
    uint32_t decoderMask() const { return decoderMask_; }
    const mappedFile& file() const { return file_; }

    std::map<std::string, std::shared_ptr<packetStream>>& streams() { return streams_; }
    const std::map<std::string, std::shared_ptr<packetStream>>& streams() const { return streams_; }

    std::shared_ptr<packetStream> findStream(const std::string& key) const;
    std::shared_ptr<packetStream> getOrCreateStream(const std::string& key,
                                                    const std::string& protocol,
                                                    int devId,
                                                    int classId,
                                                    int packetId,
                                                    const packetDef* schema);

    uint64_t decodedBytes() const { return decodedBytes_; }
    uint64_t unusedBytes() const
    {
        uint64_t total = static_cast<uint64_t>(file_.size());
        return (total >= decodedBytes_) ? (total - decodedBytes_) : 0;
    }
    void setDecodedBytes(uint64_t bytes) { decodedBytes_ = bytes; }

    void finalizeIndices();

private:
    std::string filePath_;
    uint32_t decoderMask_;
    uint64_t decodedBytes_ = 0;
    mappedFile file_;
    std::map<std::string, std::shared_ptr<packetStream>> streams_;
};

#endif // PACKET_REPOSITORY_H__
