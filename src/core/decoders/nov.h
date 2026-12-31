#ifndef NOV_H__
#define NOV_H__

// novatel decoder
#include "crc32.h"

#include <cstdint>
#include <vector>

class nov
{
public:
    nov()
    {
        count_=0;
        raw_.resize(65534);
    }

    virtual ~nov()
    {
        
    }

    int receive(uint8_t x)
    {
        int ret=0;

        raw_[count_]=x;
        
        switch( count_ )
	    {
        case	0:	if( isFirst(x)  ) { count_++; crc=crc32_.step(crcFirst(x),0); } break;
        case	1:	if( isSecond(x) ) { count_++; crc=crc32_.step(crcSecond(x),crc);  } else {ret=-count_; count_=0;} break;
        case	2:	if( isThird(x)  ) { count_++; crc32_.step(crcThird(x),crc);  } else {ret=-count_; count_=0;} break;
        case	3:	if( isLong() )
                    {	//Long Header packet (AA 44 12)
                        if( x==28 )	//header length(28)
                        {
                            count_++;
                            crc=crc32_.step(x,crc);
                        }
                        else
                        {
                            ret=-count_;
                            count_=0;
                        }
                    }
                    else
                    {
                        //Short Header packet (AA 44 13)
                        length_=x + 12 + 4;  //total= payload + header + CRC32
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

        case	4: //msg ID
        case	5: //msg ID
        case	6: // msg type
        case	7:  //port adrs
        case	8: 	//payload length
                    crc=crc32_.step(x,crc);
                    count_++;
                    break;
        case	9:	//payload length
                    if( isLong() )
                    {
                        uint16_t len;
                        len= *((uint16_t*)&raw_[8]);
                        length_=len+raw_[3]+4;	//total= payload + header + CRC32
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
                    else
                    {
                        crc=crc32_.step(x,crc);
                        count_++;
                    }
                    break;
        default:
            if( count_+4<length_ )
            {
                crc=crc32_.step(x,crc);
            }

            if( ++count_>=length_ )
            {
                uint8_t b0=raw_[0],b1=raw_[1],b2=raw_[2];
                raw_[0]=crcFirst(b0);
                raw_[1]=crcSecond(b1);
                raw_[2]=crcThird(b2);
                uint32_t fcrc,crc2;
                fcrc= *((uint32_t*)(&raw_[length_-4]));
                crc2=crc32_.calc2(raw_.data(), length_-4);
                //if( fcrc==crc )
                if( fcrc==crc2 )
                {
                    raw_[0]=b0;
                    raw_[1]=b1;
                    raw_[2]=b2;
                    ret=1;
                }
                else
                {
                    //printf("%08x %08x %08x \n", fcrc, crc,crc2);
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
    uint8_t *raw(void)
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
    virtual bool isFirst(uint8_t x)
    {
        return x==0xaa;
    }
    virtual bool isSecond(uint8_t x)
    {
        return x==0x44;
    }
    virtual bool isThird(uint8_t x)
    {
        uint8_t L4=x & 0x0f;
        uint8_t H4=(x>>4) & 0x0f;
        return (L4==2 || L4==3) && H4==1;
    }
    virtual bool isLong()
    {
        return (raw_[2] & 0x0f)==2;
    }
    virtual uint8_t crcFirst(uint8_t x)
    {
        return x;
    }
    virtual uint8_t crcSecond(uint8_t x)
    {
        return x;
    }
    virtual uint8_t crcThird(uint8_t x)
    {
        return x;
    }

protected:
    std::vector<uint8_t> raw_;

private:
    int count_;
	uint32_t crc;
    uint16_t length_;
    crc32 crc32_;
};

#endif // NOV_H__


