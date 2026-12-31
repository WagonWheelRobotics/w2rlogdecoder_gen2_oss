#ifndef UNICORE_H__
#define UNICORE_H__

// Unicore binary decoder
#include "crc32.h"

#include <cstdint>
#include <vector>

class unicore
{
public:
    unicore()
    {
        count_=0;
        raw_.resize(65534);
    }

    virtual ~unicore()
    {
        
    }

    int receive(uint8_t x)
    {
        int ret=0;

        raw_[count_]=x;
        
        switch( count_ )
	    {
        case	0:	if( x==0xaa ) { count_++; crc=crc32_.step(0xaa,0); } break;
        case	1:	if( x==0x44 ) { count_++; crc=crc32_.step(x,crc);  } else {ret=-count_; count_=0;} break;
        case	2:	if( x==0xb5 ) { count_++; crc32_.step(x,crc);  } else {ret=-count_; count_=0;} break;
        case    3:  //cpu idle
        case    4:  //msg id
        case    5:  //msg id
        case	6: 	//payload length
                    crc=crc32_.step(x,crc);
                    count_++;
                    break;
        case	7:	//payload length
                    {
                        uint16_t len;
                        len= *((uint16_t*)&raw_[6]);
                        length_=len+24+4;	//total= payload + header + CRC32
                        if( length_>=raw_.size() )
                        {	// packet is too long
                            ret=-count_;
                            count_=0;
                        }
                        else
                        {
                            crc=crc32_.step(x,crc);
                            count_++;
                        }
                    }
                    break;
        default:
            if( count_+4<length_ )
            {
                crc=crc32_.step(x,crc);
            }

            if( ++count_>=length_ )
            {
                uint32_t fcrc,crc2;
                fcrc= *((uint32_t*)(&raw_[length_-4]));
                crc2=crc32_.calc2(raw_.data(), length_-4);
                //if( fcrc==crc )
                if( fcrc==crc2 )
                {
                    ret=1;
                }
                else
                {
                    ret=-(count_-1);		//-1 because already incremented
                }
                count_=0;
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

protected:    


private:
    int count_;
	uint32_t crc;
    uint16_t length_;
    std::vector<uint8_t> raw_;
    crc32 crc32_;
};

#endif // UNICORE_H__


