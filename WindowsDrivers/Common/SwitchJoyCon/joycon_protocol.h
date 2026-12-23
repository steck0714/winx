/* SPDX-License-Identifier: GPL-2.0-only
 * Wired Nintendo Joy-Con protocol (not Lite SIO).
 * Sources: Hekate 8e1392df bdk/input/joycon.c; Switchroot kernel 2d0059fd
 * drivers/input/joystick/joycon-serdev.c. Only read calibration flash. No
 * pairing keys, firmware writes or unrequested rumble are sent.
 */
#ifndef SWITCH_JOYCON_PROTOCOL_H
#define SWITCH_JOYCON_PROTOCOL_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

enum { JcHeader=12,JcMaxPacket=256,JcMaxTx=64 };
enum jc_phase { JcOff,JcWake,JcHandshake,JcInfo,JcBaud,JcApplyBaud,
    JcDisconnect,JcConnect,JcRate,JcUserMagic,JcUserCal,JcFactoryCal,JcReportMode,JcRead,JcFailed };
enum jc_calibration { JcCalDefault,JcCalFactory,JcCalUser };
enum jc_action { JcIdle,JcSend,JcSpeed3M,JcReconnect };
typedef struct {uint8_t bytes[JcMaxPacket];unsigned used,total;} JC_STREAM;
typedef struct {uint16_t min,center,max;} JC_AXIS_CAL;
typedef struct {
    enum jc_phase phase;
    bool left,waiting,sample;
    uint8_t counter,type,battery;
    unsigned attempts,calibration;
    uint64_t due,last_input;
    JC_AXIS_CAL cal[2];
    uint32_t buttons;
    int16_t axis[2];
} JC_LINK;
typedef struct {uint16_t buttons;uint8_t hat;int16_t axis[4];} JC_PAD;

static inline uint16_t JcLe16(const uint8_t *p){return (uint16_t)(p[0]|((unsigned)p[1]<<8));}
static inline uint32_t JcLe32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline void JcPut32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
static inline uint8_t JcCrc(const uint8_t *p,unsigned n)
{
    uint8_t crc=0;while(n--){crc^=*p++;for(unsigned b=0;b<8;++b)crc=(uint8_t)((crc<<1)^((crc&128)?0x8d:0));}return crc;
}
static inline bool JcPush(JC_STREAM *s,uint8_t b)
{
    static const uint8_t magic[]={0x19,0x81,3};
    if(s->used<3&&b!=magic[s->used]){s->used=b==magic[0]?1:0;s->bytes[0]=b;return false;}
    s->bytes[s->used++]=b;
    if(s->used==5){s->total=(unsigned)JcLe16(s->bytes+3)+5;if(s->total<JcHeader||s->total>JcMaxPacket){s->used=0;return false;}}
    if(s->used<JcHeader||s->used!=s->total)return false;
    s->used=0;return true;
}
static inline unsigned JcPacket(uint8_t *out,uint8_t cmd,uint8_t sub,const uint8_t *payload,unsigned bytes)
{
    if(bytes>JcMaxTx-JcHeader)return 0;
    memset(out,0,JcHeader+bytes);out[0]=0x19;out[1]=1;out[2]=3;out[3]=(uint8_t)(7+bytes);
    out[5]=cmd;out[6]=sub;out[7]=(uint8_t)bytes;
    if(bytes){memcpy(out+JcHeader,payload,bytes);out[10]=JcCrc(payload,bytes);}
    out[11]=JcCrc(out+5,6);return JcHeader+bytes;
}
static inline unsigned JcSubcommand(JC_LINK *j,uint8_t *out,uint8_t sub,const uint8_t *data,unsigned bytes)
{
    static const uint8_t mute[]={0,1,0x40,0x40,0,1,0x40,0x40};
    uint8_t payload[32]={1,0};if(bytes>sizeof(payload)-11)return 0;
    payload[1]=j->counter++&15;memcpy(payload+2,mute,8);payload[10]=sub;
    if(bytes)memcpy(payload+11,data,bytes);
    return JcPacket(out,0x92,0,payload,11+bytes);
}
static inline void JcDefaultCalibration(JC_LINK *j)
{
    /* Published Switchroot fallback, explicitly distinguish it from EEPROM
     * calibration. These are stick ADC units, not electrical parameters. */
    j->cal[0]=j->cal[1]=(JC_AXIS_CAL){1024,2048,3072};j->calibration=JcCalDefault;
}
static inline void JcBegin(JC_LINK *j,bool left,uint64_t now)
{memset(j,0,sizeof(*j));j->left=left;j->phase=JcWake;j->due=now;JcDefaultCalibration(j);}
static inline void JcAdvance(JC_LINK *j,enum jc_phase next,uint64_t now)
{j->phase=next;j->attempts=0;j->waiting=false;j->due=now;}
static inline uint32_t JcCalAddress(const JC_LINK *j)
{
    if(j->phase==JcUserMagic)return j->left?0x8010:0x801b;
    if(j->phase==JcUserCal)return j->left?0x8012:0x801d;
    return j->left?0x603d:0x6046;
}
static inline enum jc_action JcNext(JC_LINK *j,uint64_t now,uint8_t packet[JcMaxTx],unsigned *bytes)
{
    *bytes=0;
    if(j->phase==JcOff)return JcIdle;
    if(j->phase==JcFailed)return JcReconnect;
    if(j->phase==JcApplyBaud)return JcSpeed3M;
    if(j->phase==JcRead&&j->sample&&now-j->last_input>1800){j->sample=false;j->phase=JcFailed;return JcReconnect;}
    if(now<j->due)return JcIdle;
    if(j->attempts>=(j->phase==JcHandshake?10u:3u)&&j->phase!=JcRead) {
        if(j->phase==JcUserMagic||j->phase==JcUserCal)JcAdvance(j,JcFactoryCal,now);
        else if(j->phase==JcFactoryCal){JcDefaultCalibration(j);JcAdvance(j,JcReportMode,now);}
        else {j->phase=JcFailed;j->sample=false;return JcReconnect;}
    }
    uint8_t data[5]={0};
    switch(j->phase) {
    case JcWake:packet[0]=0xa1;packet[1]=0xa2;packet[2]=0xa3;packet[3]=0xa4;*bytes=4;break;
    case JcHandshake:
        *bytes=JcPacket(packet,0xa5,2,NULL,0);packet[7]=1;packet[8]=0x7e;packet[11]=0;break;
    case JcInfo:*bytes=JcPacket(packet,0x91,1,NULL,0);break;
    case JcBaud:{uint8_t rate[8]={0xc0,0xc6,0x2d,0,0,0,0,0};*bytes=JcPacket(packet,0x91,0x20,rate,8);break;}
    case JcDisconnect:*bytes=JcPacket(packet,0x91,0x11,NULL,0);break;
    case JcConnect:*bytes=JcPacket(packet,0x91,0x10,NULL,0);break;
    case JcRate:JcPut32(data,15);*bytes=JcPacket(packet,0x91,0x12,data,4);break;
    case JcUserMagic:case JcUserCal:case JcFactoryCal:
        JcPut32(data,JcCalAddress(j));data[4]=j->phase==JcUserMagic?2:9;
        *bytes=JcSubcommand(j,packet,0x10,data,5);break;
    case JcReportMode:data[0]=0x30;*bytes=JcSubcommand(j,packet,3,data,1);break;
    case JcRead:data[0]=0x1f;*bytes=JcPacket(packet,0x92,0,data,1);break;
    default:return JcIdle;
    }
    return *bytes?JcSend:JcIdle;
}
/* Do not advance a command merely because it was built/queued in software. */
static inline void JcSent(JC_LINK *j,uint64_t now,bool success)
{
    if(!success){j->phase=JcFailed;j->sample=false;return;}
    if(j->phase==JcWake){JcAdvance(j,JcHandshake,now+4);return;}
    j->waiting=true;++j->attempts;
    j->due=now+(j->phase==JcRead?15:j->phase==JcHandshake?4:
        j->phase>=JcUserMagic&&j->phase<=JcFactoryCal?1000:100);
}
static inline void JcBaudApplied(JC_LINK *j,uint64_t now,bool success)
{if(j->phase==JcApplyBaud)JcAdvance(j,success?JcDisconnect:JcFailed,now);}
static inline void JcPair12(const uint8_t *p,unsigned *x,unsigned *y)
{*x=p[0]|((unsigned)(p[1]&15)<<8);*y=(p[1]>>4)|((unsigned)p[2]<<4);}
static inline bool JcCalibration(JC_LINK *j,const uint8_t raw[9],unsigned source)
{
    unsigned x[3],y[3];for(unsigned i=0;i<3;++i)JcPair12(raw+3*i,&x[i],&y[i]);
    unsigned c=j->left?1:0,lo=j->left?2:1,hi=j->left?0:2;
    if(!x[lo]||!y[lo]||!x[hi]||!y[hi]||x[lo]>x[c]||y[lo]>y[c]||
       x[c]+x[hi]>4095||y[c]+y[hi]>4095)return false;
    j->cal[0]=(JC_AXIS_CAL){(uint16_t)(x[c]-x[lo]),(uint16_t)x[c],(uint16_t)(x[c]+x[hi])};
    j->cal[1]=(JC_AXIS_CAL){(uint16_t)(y[c]-y[lo]),(uint16_t)y[c],(uint16_t)(y[c]+y[hi])};
    j->calibration=source;return true;
}
static inline int16_t JcAxis(const JC_AXIS_CAL *c,unsigned raw)
{
    int value=(int)raw-c->center,span=value<0?c->center-c->min:c->max-c->center;
    if(!span)return 0;int result=value*32767/span;
    if(result>32767)result=32767;if(result<-32767)result=-32767;return (int16_t)result;
}
static inline bool JcFrame(JC_LINK *j,const uint8_t *p,unsigned n,uint64_t now)
{
    if(n<JcHeader||n>JcMaxPacket||p[0]!=0x19||p[1]!=0x81||p[2]!=3||JcLe16(p+3)+5u!=n)return false;
    /* Receive CRC fields are not required by the pinned native Joy-Con
     * implementations. Do not impose the Lite SIO checksum rule on them. */
    if(j->waiting&&p[5]==0xa5&&j->phase==JcHandshake){JcAdvance(j,JcInfo,now);return false;}
    if(j->waiting&&p[5]==0x94) {
        switch(j->phase) {
        case JcInfo:
            if(p[6]==1&&!p[9]&&n>=19){j->type=p[12];JcAdvance(j,j->type==(j->left?1:2)?JcBaud:JcFailed,now);}break;
        case JcBaud:if(p[6]==0x20&&!p[9])JcAdvance(j,JcApplyBaud,now);break;
        case JcDisconnect:if(p[6]==0x11&&p[9]==15)JcAdvance(j,JcConnect,now);break;
        case JcConnect:if(p[6]==0x10&&!p[9])JcAdvance(j,JcRate,now);break;
        case JcRate:if(p[6]==0x12&&!p[9])JcAdvance(j,JcUserMagic,now);break;
        default:break;
        }return false;
    }
    if(p[5]!=0x92||n<JcHeader+12)return false;
    const uint8_t *hid=p+JcHeader;unsigned size=n-JcHeader;
    if(hid[0]==0x21&&size>=15&&j->waiting&&(hid[13]&0x80)) {
        if(hid[14]==0x10&&size>=20&&j->phase>=JcUserMagic&&j->phase<=JcFactoryCal) {
            unsigned bytes=j->phase==JcUserMagic?2:9;
            if(JcLe32(hid+15)!=JcCalAddress(j)||hid[19]!=bytes||size<20+bytes)return false;
            if(j->phase==JcUserMagic)JcAdvance(j,hid[20]==0xb2&&hid[21]==0xa1?JcUserCal:JcFactoryCal,now);
            else {
                bool valid=JcCalibration(j,hid+20,j->phase==JcUserCal?JcCalUser:JcCalFactory);
                if(!valid&&j->phase==JcUserCal)JcAdvance(j,JcFactoryCal,now);
                else {if(!valid)JcDefaultCalibration(j);JcAdvance(j,JcReportMode,now);}
            }
        } else if(hid[14]==3&&j->phase==JcReportMode)JcAdvance(j,JcRead,now);
    }
    if(j->phase!=JcRead||(hid[0]!=0x30&&hid[0]!=0x21))return false;
    uint32_t buttons=hid[3]|((uint32_t)hid[4]<<8)|((uint32_t)hid[5]<<16);
    j->buttons=buttons&(j->left?0xff2900u:0x0056ffu);j->battery=hid[2]>>4;
    unsigned x,y;JcPair12(hid+(j->left?6:9),&x,&y);
    j->axis[0]=JcAxis(&j->cal[0],x);j->axis[1]=(int16_t)-JcAxis(&j->cal[1],y);
    j->last_input=now;j->sample=true;return true;
}
static inline void JcCombine(const JC_LINK *left,const JC_LINK *right,JC_PAD *pad)
{
    static const uint8_t bits[]={2,3,0,1,22,6,23,7,8,9,11,10,12,13};
    static const uint8_t hat[3][3]={{7,0,1},{6,8,2},{5,4,3}};
    memset(pad,0,sizeof(*pad));uint32_t b=0;
    if(left->sample){b|=left->buttons;pad->axis[0]=left->axis[0];pad->axis[1]=left->axis[1];}
    if(right->sample){b|=right->buttons;pad->axis[2]=right->axis[0];pad->axis[3]=right->axis[1];}
    for(unsigned i=0;i<sizeof(bits);++i)pad->buttons|=(uint16_t)(((b>>bits[i])&1u)<<i);
    unsigned d=(b>>16)&15;int x=!!(d&4)-!!(d&8),y=!!(d&1)-!!(d&2);pad->hat=hat[y+1][x+1];
}
#endif
