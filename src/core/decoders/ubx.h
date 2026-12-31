#ifndef UBLOX_H__
#define UBLOX_H__

// ublox decoder

#include <cstdint>
#include <vector>

class ubx
{
public:
    ubx()
    {
        count_=0;
        raw_.resize(65534);
    }

    virtual ~ubx()
    {
        
    }

    int receive(uint8_t x)
    {
        int ret=0;

        if( count_>=2 )
        {
            cs[0]+=x;
            cs[1]+=cs[0];
        }

        raw_[count_]=x;
        
        switch(count_)
        {
        case	0:	if( isFirst(x) ) {count_++;} break;
        case	1:	if( isSecond(x)) {count_++; cs[0]=cs[1]=0;} else {count_=0;ret=-1;} break;
        case	2:  if(!x) {count_=0; ret=-1;} else {count_++;} break; //class
        case	3:	//id
        case	4:	//length L
                    count_++; break;
        case	5:	//length H
                    count_++;
                    length_=(*(uint16_t*)&raw_[4] )+2+1+1+2; //payload + header
                    if( (length_+2)>=(int)raw_.size() )//payload + header + csum
                    {
                        ret=-4;
                        count_=0;	//too long frame,ignore
                    }
                    if(length_==6)
                    {//no payload, capture checksum now
                        csf[0]=cs[0];
                        csf[1]=cs[1];
                    }
                    break;
        default:
            if( count_==length_-1 )
            {	//uend of data frame,remain 2 bytes of checksum
                csf[0]=cs[0];
                csf[1]=cs[1];
                count_++;
            }
            else if( count_>=((int)length_-1+2) )
            {	//checksum received
                if( (csf[1]==raw_[count_])&&(csf[0]==raw_[count_-1]) )
                {// checksum ok
                    length_+=2;
                    ret=1;
                }
                else
                {// checksum error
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

    static void update_cs(void *raw)
    {
        uint8_t *buf = (uint8_t*)raw;
        uint8_t a=0,b=0;
        uint16_t i,len;
        len=6 + *((uint16_t*)&buf[4]) -2;

        for(i=0;i<len;i++)
        {
            a+=buf[2+i];
            b+=a;
        }

        buf[2+i]=a;
        buf[3+i]=b;
    }


protected:    
    virtual bool isFirst(uint8_t x)
    {
        return x==0xb5 || x==0xb6 || x==0xb7 || x=='W';
    }
    virtual bool isSecond(uint8_t x)
    {
        auto &x0=raw_.at(0);
        if(x0==0xb5) return x==0x62;
        if(x0==0xb6) return x==0x62;
        if(x0==0xb7) return x==0x62;
        if(x0=='W') return x=='2';
        return false;
    }

protected:
    std::vector<uint8_t> raw_;
 
private:
    int count_;
    uint8_t cs[2];
    uint8_t csf[2];
    uint16_t length_;
};


#endif // UBLOX_H__
