#include "decoders/decoderRegistry.h"

#include "decoders/nov.h"
#include "decoders/sbf.h"
#include "decoders/sbp.h"
#include "decoders/ubx.h"
#include "decoders/unicore.h"

namespace
{

class ubxStreamDecoder : public ubx
{
protected:
    bool isFirst(uint8_t x) override
    {
        return (x >= 0xb5 && x <= 0xb7) || x == 'W';
    }

    bool isSecond(uint8_t x) override
    {
        const uint8_t x0 = raw_.at(0);
        if (x0 >= 0xb5 && x0 <= 0xb7)
        {
            return x == 0x62;
        }
        if (x0 == 'W')
        {
            return x == '2';
        }
        return false;
    }
};

} // namespace

decoderRegistry& decoderRegistry::instance()
{
    static decoderRegistry inst;
    return inst;
}

decoderRegistry::decoderRegistry()
{
    registerBuiltInDecoders();
    registerExtraDecoders(*this);
}

void decoderRegistry::registerDecoder(decoderDescriptor desc)
{
    for (auto& existing : decoders_)
    {
        if (existing.maskBit == desc.maskBit || existing.id == desc.id)
        {
            existing = std::move(desc);
            return;
        }
    }
    decoders_.push_back(std::move(desc));
}

const decoderDescriptor* decoderRegistry::findByBit(uint32_t bit) const
{
    for (const auto& d : decoders_)
    {
        if (d.maskBit == bit)
        {
            return &d;
        }
    }
    return nullptr;
}

const decoderDescriptor* decoderRegistry::findById(const std::string& id) const
{
    for (const auto& d : decoders_)
    {
        if (d.id == id)
        {
            return &d;
        }
    }
    return nullptr;
}

uint32_t decoderRegistry::defaultMask() const
{
    uint32_t mask = 0;
    for (const auto& d : decoders_)
    {
        if (d.defaultEnabled)
        {
            mask |= d.maskBit;
        }
    }
    return mask;
}

uint32_t decoderRegistry::filterMaskForFile(uint32_t mask, const uint8_t* head, size_t size) const
{
    uint32_t effective = mask;
    for (const auto& d : decoders_)
    {
        if ((effective & d.maskBit) != 0 && d.acceptFileHeader)
        {
            if (!d.acceptFileHeader(head, size))
            {
                effective &= ~d.maskBit;
            }
        }
    }
    return effective;
}

void decoderRegistry::registerBuiltInDecoders()
{
    // UBX / W2R
    {
        decoderDescriptor d;
        d.maskBit = kMaskUbx;
        d.id = "UBX";
        d.displayLabel = "UBX";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.factory = []() { return std::make_unique<streamDecoderAdapter<ubxStreamDecoder>>(); };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 4)
            {
                if (raw[0] == 'W' && raw[1] == '2')
                {
                    outProtocol = "W2R";
                    outDevId = 0;
                }
                else
                {
                    outProtocol = "UBX";
                    outDevId = (raw[0] >= 0xb5) ? static_cast<int>(raw[0] - 0xb5) : 0;
                }
                outClassId = raw[2];
                outPacketId = raw[3];
            }
        };
        registerDecoder(std::move(d));
    }

    // NovAtel (NOV)
    {
        decoderDescriptor d;
        d.maskBit = kMaskNov;
        d.id = "NOV";
        d.displayLabel = "NOV";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.factory = []() { return std::make_unique<streamDecoderAdapter<nov>>(); };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 6)
            {
                outProtocol = "NOV";
                outClassId = 0;
                outPacketId = static_cast<int>(raw[4]) | (static_cast<int>(raw[5]) << 8);
                outDevId = (raw[2] == 0x13) ? 0 : static_cast<int>(raw[2] - 0x12);
                if (outDevId < 0) outDevId = 0;
            }
        };
        registerDecoder(std::move(d));
    }

    // Septentrio (SBF)
    {
        decoderDescriptor d;
        d.maskBit = kMaskSbf;
        d.id = "SBF";
        d.displayLabel = "SBF";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.factory = []() { return std::make_unique<streamDecoderAdapter<sbf>>(); };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 6)
            {
                outProtocol = "SBF";
                uint16_t msgId = static_cast<uint16_t>(raw[4]) | (static_cast<uint16_t>(raw[5]) << 8);
                outClassId = (msgId >> 13) & 0x07;
                outPacketId = msgId & 0x1fff;
                outDevId = 0;
            }
        };
        registerDecoder(std::move(d));
    }

    // Unicore
    {
        decoderDescriptor d;
        d.maskBit = kMaskUnicore;
        d.id = "UNICORE";
        d.displayLabel = "UNICORE";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.factory = []() { return std::make_unique<streamDecoderAdapter<unicore>>(); };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 6)
            {
                outProtocol = "UNICORE";
                outClassId = 0;
                outPacketId = static_cast<int>(raw[4]) | (static_cast<int>(raw[5]) << 8);
                outDevId = 0;
            }
        };
        registerDecoder(std::move(d));
    }

    // SwiftNav (SBP) - disabled by default (1-byte 0x55 sync causes false positives)
    {
        decoderDescriptor d;
        d.maskBit = kMaskSbp;
        d.id = "SBP";
        d.displayLabel = "SBP";
        d.defaultEnabled = false;
        d.showInDialog = true;
        d.factory = []() { return std::make_unique<streamDecoderAdapter<sbp>>(); };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 6)
            {
                outProtocol = "SBP";
                uint16_t msgId = static_cast<uint16_t>(raw[1]) | (static_cast<uint16_t>(raw[2]) << 8);
                outClassId = 0;
                if (msgId == 0x020A && length >= 6 + 34)
                {
                    uint8_t flags = raw[6 + 33];
                    if ((flags >> 3) & 0x03) outClassId = 1;
                }
                else if (msgId == 0x020E && length >= 6 + 22)
                {
                    uint8_t flags = raw[6 + 21];
                    if ((flags >> 3) & 0x03) outClassId = 1;
                }
                outPacketId = msgId & 0x1fff;
                outDevId = 0;
            }
        };
        registerDecoder(std::move(d));
    }
}
