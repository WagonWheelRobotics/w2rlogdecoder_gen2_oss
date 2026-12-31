#ifndef MPX_H__
#define MPX_H__

#include <cstdint>
#include <memory>
#include <vector>

#include "decoders/decoderRegistry.h"

class mpx
{
public:
    static constexpr uint32_t MASK_UBX     = decoderRegistry::kMaskUbx;
    static constexpr uint32_t MASK_NOV     = decoderRegistry::kMaskNov;
    static constexpr uint32_t MASK_SBF     = decoderRegistry::kMaskSbf;
    static constexpr uint32_t MASK_UNICORE = decoderRegistry::kMaskUnicore;
    static constexpr uint32_t MASK_SBP     = decoderRegistry::kMaskSbp;

    static uint32_t defaultMask()
    {
        return decoderRegistry::instance().defaultMask();
    }

    mpx()
        : enableMask_(0),
          exclusiveIndex_(-1)
    {
    }

    virtual ~mpx() = default;

    void init(uint32_t enableMask = defaultMask())
    {
        active_.clear();
        enableMask_ = enableMask;
        exclusiveIndex_ = -1;

        for (const auto& desc : decoderRegistry::instance().decoders())
        {
            if ((enableMask_ & desc.maskBit) != 0 && desc.factory)
            {
                activeDecoder entry;
                entry.desc = &desc;
                entry.impl = desc.factory();
                if (entry.impl)
                {
                    active_.push_back(std::move(entry));
                }
            }
        }
    }

    uint32_t enableMask() const
    {
        return enableMask_;
    }

    int receive(uint8_t x, const uint8_t** raw, uint16_t* length, const decoderDescriptor** outDesc)
    {
        if (exclusiveIndex_ >= 0 && static_cast<size_t>(exclusiveIndex_) < active_.size())
        {
            auto& entry = active_[static_cast<size_t>(exclusiveIndex_)];
            int r = entry.impl->receive(x);
            if (r == 1)
            {
                *raw = entry.impl->raw();
                *length = entry.impl->length();
                if (outDesc) *outDesc = entry.desc;
                return 1;
            }
            return (r < 0) ? r : 0;
        }

        for (size_t i = 0; i < active_.size(); ++i)
        {
            auto& entry = active_[i];
            int r = entry.impl->receive(x);
            if (r == 1)
            {
                *raw = entry.impl->raw();
                *length = entry.impl->length();
                if (outDesc) *outDesc = entry.desc;
                if (entry.desc->exclusiveOnFirstMatch)
                {
                    exclusiveIndex_ = static_cast<int>(i);
                }
                resetOther(i);
                return 1;
            }
            else if (r < 0)
            {
                if (!inProgress(i))
                {
                    return r;
                }
            }
        }
        return 0;
    }

    void reset()
    {
        for (auto& entry : active_)
        {
            entry.impl->reset();
        }
    }

private:
    struct activeDecoder
    {
        const decoderDescriptor* desc = nullptr;
        std::unique_ptr<streamDecoderBase> impl;
    };

    void resetOther(size_t selfIdx)
    {
        for (size_t i = 0; i < active_.size(); ++i)
        {
            if (i != selfIdx)
            {
                active_[i].impl->reset();
            }
        }
    }

    bool inProgress(size_t selfIdx) const
    {
        for (size_t i = 0; i < active_.size(); ++i)
        {
            if (i != selfIdx && active_[i].impl->count() > 0)
            {
                return true;
            }
        }
        return false;
    }

    std::vector<activeDecoder> active_;
    uint32_t enableMask_;
    int exclusiveIndex_;
};

#endif // MPX_H__
