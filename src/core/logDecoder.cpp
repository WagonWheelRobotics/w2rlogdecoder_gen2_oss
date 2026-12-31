#include "logDecoder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <future>
#include <thread>

#include "decoders/mpx.h"

logDecoder::logDecoder(const schemaRegistry& registry)
    : registry_(registry)
{
}

void logDecoder::extractPacketIdentity(const decoderDescriptor* desc,
                                       const uint8_t* raw,
                                       uint16_t length,
                                       std::string& outProtocol,
                                       int& outDevId,
                                       int& outClassId,
                                       int& outPacketId)
{
    outProtocol = "UNKNOWN";
    outDevId = 0;
    outClassId = 0;
    outPacketId = 0;

    if (desc && desc->extractIdentity)
    {
        desc->extractIdentity(raw, length, outProtocol, outDevId, outClassId, outPacketId);
    }
}

std::shared_ptr<logFileData> logDecoder::decodeFile(const std::string& filePath,
                                                    uint32_t decoderMask,
                                                    const std::atomic<bool>* cancelFlag,
                                                    std::function<void(uint64_t, uint64_t)> progressCb) const
{
    auto data = std::make_shared<logFileData>();
    if (!data->openFile(filePath, decoderMask))
    {
        return nullptr;
    }

    const uint8_t* buf = data->file().data();
    const size_t totalSize = data->file().size();

    uint32_t effectiveMask = decoderRegistry::instance().filterMaskForFile(decoderMask, buf, totalSize);

    mpx decoder;
    decoder.init(effectiveMask);

    const uint8_t* pktRaw = nullptr;
    uint16_t pktLen = 0;
    const decoderDescriptor* pktDesc = nullptr;

    const size_t progressStep = std::max<size_t>(1, totalSize / 100);
    size_t nextProgress = progressStep;
    uint64_t decodedBytes = 0;

    for (size_t i = 0; i < totalSize; ++i)
    {
        if (cancelFlag && cancelFlag->load())
        {
            return nullptr;
        }
        if (progressCb && i >= nextProgress)
        {
            progressCb(static_cast<uint64_t>(i), static_cast<uint64_t>(totalSize));
            nextProgress += progressStep;
        }

        int ret = decoder.receive(buf[i], &pktRaw, &pktLen, &pktDesc);
        if (ret == 1)
        {
            if (pktLen == 0 || i + 1 < pktLen)
            {
                continue;
            }
            decodedBytes += pktLen;
            uint64_t pktOffset = static_cast<uint64_t>(i + 1 - pktLen);

            std::string proto;
            int devId = 0;
            int classId = 0;
            int packetId = 0;
            extractPacketIdentity(pktDesc, pktRaw, pktLen,
                                  proto, devId, classId, packetId);

            const packetDef* schema = registry_.find(proto, classId, packetId);
            std::string key = proto + "/" + std::to_string(devId) + "/";
            if (schema)
            {
                key += schema->name;
            }
            else
            {
                char idBuf[32];
                std::snprintf(idBuf, sizeof(idBuf), "0x%02X-0x%02X", classId, packetId);
                key += idBuf;
            }

            auto stream = data->getOrCreateStream(key, proto, devId, classId, packetId, schema);
            packetEntry entry;
            entry.fileOffset = pktOffset;
            entry.length = pktLen;
            if (schema && schema->hasRepeatBlocks())
            {
                entry.repeatRows = static_cast<uint32_t>(
                    packetSchemaDecoder::countRepeatRows(*schema, buf + pktOffset, pktLen));
            }
            else
            {
                entry.repeatRows = 1;
            }
            if (static_cast<int>(pktLen) > stream->maxPacketLength)
            {
                stream->maxPacketLength = static_cast<int>(pktLen);
            }
            stream->entries.push_back(entry);
        }
        else if (ret < 0)
        {
            // Rewind stream index on checksum/frame failure so overlapping headers aren't missed
            size_t rewind = static_cast<size_t>(-ret);
            if (rewind <= i)
            {
                i -= rewind;
            }
        }
    }

    if (progressCb)
    {
        progressCb(static_cast<uint64_t>(totalSize), static_cast<uint64_t>(totalSize));
    }

    data->setDecodedBytes(std::min<uint64_t>(decodedBytes, static_cast<uint64_t>(totalSize)));
    data->finalizeIndices();
    return data;
}

std::vector<std::shared_ptr<logFileData>> logDecoder::decodeFilesParallel(
    const std::vector<decodeRequest>& requests,
    const std::atomic<bool>* cancelFlag,
    decodeProgressCallback progressCb) const
{
    std::vector<std::shared_ptr<logFileData>> results(requests.size());
    std::vector<std::future<void>> futures;
    futures.reserve(requests.size());

    for (size_t idx = 0; idx < requests.size(); ++idx)
    {
        futures.push_back(std::async(std::launch::async, [&, idx]()
        {
            auto cb = [&, idx](uint64_t done, uint64_t total)
            {
                if (progressCb)
                {
                    progressCb(idx, done, total);
                }
            };
            results[idx] = decodeFile(requests[idx].filePath, requests[idx].decoderMask, cancelFlag, cb);
        }));
    }

    for (auto& f : futures)
    {
        f.get();
    }
    return results;
}
