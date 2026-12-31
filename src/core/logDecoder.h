#ifndef LOG_DECODER_H__
#define LOG_DECODER_H__

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "packetRepository.h"
#include "schema/packetSchema.h"

struct decodeRequest
{
    std::string filePath;
    uint32_t decoderMask = 0;
};

using decodeProgressCallback = std::function<void(size_t fileIdx, uint64_t bytesDone, uint64_t totalBytes)>;

class logDecoder
{
public:
    explicit logDecoder(const schemaRegistry& registry);

    std::shared_ptr<logFileData> decodeFile(const std::string& filePath,
                                            uint32_t decoderMask,
                                            const std::atomic<bool>* cancelFlag = nullptr,
                                            std::function<void(uint64_t, uint64_t)> progressCb = nullptr) const;

    std::vector<std::shared_ptr<logFileData>> decodeFilesParallel(
        const std::vector<decodeRequest>& requests,
        const std::atomic<bool>* cancelFlag = nullptr,
        decodeProgressCallback progressCb = nullptr) const;

    static void extractPacketIdentity(const struct decoderDescriptor* desc,
                                      const uint8_t* raw,
                                      uint16_t length,
                                      std::string& outProtocol,
                                      int& outDevId,
                                      int& outClassId,
                                      int& outPacketId);

private:
    const schemaRegistry& registry_;
};

#endif // LOG_DECODER_H__
