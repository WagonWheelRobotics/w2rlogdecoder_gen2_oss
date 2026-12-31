#ifndef DECODER_REGISTRY_H__
#define DECODER_REGISTRY_H__

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class streamDecoderBase
{
public:
    virtual ~streamDecoderBase() = default;

    virtual int receive(uint8_t x) = 0;
    virtual const uint8_t* raw() const = 0;
    virtual uint16_t length() const = 0;
    virtual int count() const = 0;
    virtual void reset() = 0;
};

template <typename TDecoder>
class streamDecoderAdapter : public streamDecoderBase
{
public:
    int receive(uint8_t x) override
    {
        return impl_.receive(x);
    }

    const uint8_t* raw() const override
    {
        return impl_.raw();
    }

    uint16_t length() const override
    {
        return impl_.length();
    }

    int count() const override
    {
        return impl_.count();
    }

    void reset() override
    {
        impl_.reset();
    }

private:
    TDecoder impl_;
};

struct decoderDescriptor
{
    uint32_t maskBit = 0;
    std::string id;
    std::string displayLabel;
    bool defaultEnabled = true;
    bool showInDialog = true;
    bool exclusiveOnFirstMatch = false;

    std::function<std::unique_ptr<streamDecoderBase>()> factory;
    std::function<bool(const uint8_t* fileHead, size_t fileSize)> acceptFileHeader;
    std::function<void(const uint8_t* raw,
                       uint16_t length,
                       std::string& outProtocol,
                       int& outDevId,
                       int& outClassId,
                       int& outPacketId)> extractIdentity;
};

class decoderRegistry
{
public:
    static constexpr uint32_t kMaskUbx     = (1u << 0);
    static constexpr uint32_t kMaskNov     = (1u << 1);
    static constexpr uint32_t kMaskSbf     = (1u << 2);
    static constexpr uint32_t kMaskUnicore = (1u << 3);
    static constexpr uint32_t kMaskSbp     = (1u << 4);

    static decoderRegistry& instance();

    void registerDecoder(decoderDescriptor desc);

    const std::vector<decoderDescriptor>& decoders() const
    {
        return decoders_;
    }

    const decoderDescriptor* findByBit(uint32_t bit) const;
    const decoderDescriptor* findById(const std::string& id) const;

    uint32_t defaultMask() const;
    uint32_t filterMaskForFile(uint32_t mask, const uint8_t* head, size_t size) const;

private:
    decoderRegistry();
    void registerBuiltInDecoders();

    std::vector<decoderDescriptor> decoders_;
};

// Build-time extension hook (empty in OSS; replaced by private build when needed)
void registerExtraDecoders(decoderRegistry& registry);

#endif // DECODER_REGISTRY_H__
