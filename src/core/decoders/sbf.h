#ifndef SBF_H__
#define SBF_H__

// septentrio sbf decoder

#include <cstdint>
#include <vector>

#include "crc16.h"

class sbf
{
public:
    sbf()
    {
        count_=0;
        raw_.resize(65534);
    }

    virtual ~sbf()
    {
        
    }

    int receive(uint8_t x)
    {
        int ret=0;

        raw_[count_]=x;

        switch(count_)
        {
        case	0:	if( x==0x24 ) {count_++;} break;
        case    1:  if( x==0x40 ) {count_++;} else {count_=0; ret=-1;} break;
        case    2:  //crc L
        case    3:  //crc H
        case    4:  //id L
        case    5:  //id H
        case    6:  //length L
                    count_++; break;
        case	7:	//length
                    count_++;
                    length_=(uint16_t)raw_[6] | ((uint16_t)x)<<8;
                    if( (length_)>=raw_.size() || (length_)<4)
                    {
                        ret=-7;
                        count_=0;	//too long frame or too short, ignore
                    }
                    break;
        default:
            if( count_>=(length_-1) )
            {
                uint16_t crc1 = crc16_.calc((const uint8_t*)&raw_[4], length_-4,0);
                uint16_t crc2 = *((uint16_t*)&raw_[2]);
                if(crc1 == crc2)
                {// crc ok
                    ret=1;
                }
                else
                {// crc error
                    ret=-(count_-1);
                }
                count_=0;
            }
            else
            {
                if( ++count_>=(int)raw_.size() ) count_=0;	//redundant
            }
        }
        return ret;
    }

    const uint8_t *raw(void) const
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
        count_=0;
    }

private:
    int count_;
    uint16_t length_;
    std::vector<uint8_t> raw_;
    crc16 crc16_;
};

#endif // SBF_H
