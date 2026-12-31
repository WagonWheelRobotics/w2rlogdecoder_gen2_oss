#ifndef SBP_H__
#define SBP_H__

// Swift Binary Protocol (SBP) stream decoder
// Little-endian machine assumed

#include <cstdint>
#include <vector>
#include "crc16.h"

class sbp
{
public:
    sbp()
    {
        count_ = 0;
        length_ = 0;
        raw_.resize(512);
    }

    virtual ~sbp()
    {
    }

    int receive(uint8_t x)
    {
        int ret = 0;
        raw_[count_] = x;

        switch (count_)
        {
        case 0:
            if (x == 0x55)
            {
                count_++;
            }
            break;
        case 1: // msg type L
        case 2: // msg type H
        case 3: // sender L
        case 4: // sender H
            count_++;
            break;
        case 5: // payload length
            count_++;
            length_ = static_cast<uint16_t>(x) + 6 + 2; // header(6) + payload + crc(2)
            if (length_ >= static_cast<int>(raw_.size()))
            {
                ret = -5;
                count_ = 0;
            }
            break;
        default:
            if (count_ >= (static_cast<int>(length_) - 1))
            {
                uint16_t crcCalc = crc_.calc(&raw_[1], static_cast<uint32_t>(length_ - 3), 0);
                uint16_t crcRecv = static_cast<uint16_t>(raw_[length_ - 2]) |
                                   (static_cast<uint16_t>(raw_[length_ - 1]) << 8);
                if (crcCalc == crcRecv)
                {
                    ret = 1;
                }
                else
                {
                    ret = -(count_ - 1);
                }
                count_ = 0;
            }
            else
            {
                if (++count_ >= static_cast<int>(raw_.size()))
                {
                    count_ = 0;
                }
            }
            break;
        }
        return ret;
    }

    const uint8_t* raw(void) const
    {
        return raw_.data();
    }

    uint8_t* raw(void)
    {
        return raw_.data();
    }

    uint16_t length(void) const
    {
        return length_;
    }

    int count(void) const
    {
        return count_;
    }

    void reset(void)
    {
        count_ = 0;
    }

private:
    std::vector<uint8_t> raw_;
    crc16 crc_;
    int count_;
    uint16_t length_;
};

#endif // SBP_H__
