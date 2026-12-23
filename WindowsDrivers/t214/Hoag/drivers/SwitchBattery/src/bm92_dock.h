/* SPDX-License-Identifier: GPL-2.0-or-later
 * BM92T PD/DP and Nintendo dock protocol, adapted from CTCaer's bm92txx.c
 * (Copyright 2020-2023 CTCaer), Switchroot kernel 2d0059fd3167a8df756de2aa0489d4aa70a9fc15.
 * Board lane counts: DTS cf785c4c176499b301170d79fe57b77f365b73cd.
 * The caller serializes commands and read-to-clear alerts with its IRQ path.
 * No GPIO, charger, SOR, hard reset or independent I2C owner lives here.
 */
#ifndef SWBAT_BM92_DOCK_H
#define SWBAT_BM92_DOCK_H
#include <stdint.h>
#include <string.h>

enum { SwDockUnsupported=-1, SwDockProtocol=-2, SwDockTimeout=-3, SwDockBusy=-4 };
enum SWDOCK_PHASE {
    SwDockIdle, SwDockContract, SwDockPowerReady, SwDockSwap,
    SwDockVdm, SwDockAccept, SwDockEnterDp, SwDockConfigureDp,
    SwDockHubDelay, SwDockHubRetry, SwDockReady, SwDockFailed,
    SwDockAbort, SwDockExitDp
};
enum SWDOCK_MESSAGE { SwDockIdentity, SwDockSvid, SwDockMode, SwDockEnterNintendo,
    SwDockQueryNintendo, SwDockLed, SwDockHub, SwDockExitNintendo };
typedef struct {
    void *context;
    int32_t (*read)(void *, uint8_t, uint8_t *, uint32_t);
    int32_t (*write)(void *, uint8_t, const uint8_t *, uint32_t);
} SWDOCK_IO;
typedef struct {
    uint32_t phase, message, epoch, lanes, max_lanes, retries;
    uint32_t pdo, rdo, input_ma;
    uint64_t deadline, not_before;
    int32_t error;
    uint16_t dp_status;
    uint8_t owned, dp_owned, nintendo, nd_entered, configured, hub_ready;
    uint8_t drd, stopping, side, old_hub;
} SWDOCK_STATE;

static inline uint32_t SwDockLe32(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static inline void SwDockPut32(uint8_t *p,uint32_t v)
{ for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(i*8)); }
static inline unsigned SwDockBoardLanes(unsigned board)
{ return board==SwBatAula?4:(board==SwBatErista||board==SwBatIowa?2:0); }
static inline int32_t SwDockFail(SWDOCK_STATE *d,int32_t error)
{ d->error=error;d->phase=SwDockFailed;d->configured=d->hub_ready=0;return error; }
static inline int32_t SwDockRead16(const SWDOCK_IO *io,uint8_t reg,uint16_t *v)
{
    uint8_t b[2];int32_t s=io->read(io->context,reg,b,2);
    if (!s) *v=(uint16_t)(b[0]|((uint16_t)b[1]<<8));return s;
}
static inline int32_t SwDockCommand(SWDOCK_STATE *d,const SWDOCK_IO *io,
                                    uint16_t cmd,unsigned phase,uint64_t now)
{
    uint8_t b[2]={(uint8_t)cmd,(uint8_t)(cmd>>8)};
    /* A failed bus transaction can still have delivered the command. */
    d->owned=1;d->phase=phase;d->deadline=now+5000;
    int32_t s=io->write(io->context,0x05,b,2);
    return s?SwDockFail(d,s):0;
}
static inline int32_t SwDockSend(SWDOCK_STATE *d,const SWDOCK_IO *io,
                                 unsigned message,uint64_t now)
{
    static const uint8_t msg[][13]={
        {4,1,0x80,0,0xff}, {4,2,0x80,0,0xff}, {4,3,0x80,1,0xff},
        {4,4,0x81,0x7e,5}, {8,0,0,0x7e,5,0,1,0x16,0},
        {12,0,0,0x7e,5,1,1,1,0,128,0,0,64},
        {8,0,0,0x7e,5,1,1,0x20,0}, {4,5,0x81,0x7e,5}
    };
    if (message>=sizeof(msg)/sizeof(msg[0])) return SwDockFail(d,SwDockProtocol);
    d->message=message;
    int32_t s=io->write(io->context,0x60,msg[message],1+msg[message][0]);
    if (s) return SwDockFail(d,s);
    if(message==SwDockEnterNintendo)d->nd_entered=1; /* entry may reach peer before a lost ACK */
    return SwDockCommand(d,io,0x1111,SwDockVdm,now);
}
static inline int SwDockAck(const uint8_t *v,unsigned bytes,unsigned cmd,unsigned position,unsigned svid)
{
    return v[0]>=bytes && v[0]<=28 && !(v[0]&3) && v[1]==(0x40|cmd) &&
           v[2]==(0x80|position) && v[3]==(uint8_t)svid && v[4]==(uint8_t)(svid>>8);
}
static inline int SwDockNintendoReply(const uint8_t *v,unsigned bytes,unsigned cmd)
{
    return v[0]>=bytes && v[0]<=28 && !(v[0]&3) && v[1]==0x40 && v[2]==0 &&
           v[3]==0x7e && v[4]==5 && v[6]==2 && v[7]==cmd+1;
}

/* Only fixed PDOs, the source's 5/9/12/15 V and <=3 A. A dock identified
 * by its first 5 V/500 mA PDO requires the reference's 15 V/2.6..3 A PDO.
 * This does not program charger input current; the existing board policy
 * applies the actually negotiated contract after PS_RDY completion.
 */
static inline int32_t SwDockSelectPdo(SWDOCK_STATE *d,unsigned board,const uint8_t *v)
{
    if (v[0]<4 || v[0]>28 || (v[0]&3)) return SwDockProtocol;
    unsigned count=v[0]/4,selected=0,best=0;uint32_t chosen=0;
    uint32_t first=SwDockLe32(v+1);
    int dock=count==2 && !(first>>30) && ((first>>10)&1023)==100 && (first&1023)==50;
    for (unsigned i=0;i<count;++i) {
        uint32_t p=SwDockLe32(v+1+4*i);
        unsigned mv=((p>>10)&1023)*50,ma=(p&1023)*10,w=mv*ma;
        if ((p>>30) || (mv!=5000&&mv!=9000&&mv!=12000&&mv!=15000) || ma>3000) continue;
        if (dock && (i!=1 || mv!=15000 || ma<2600)) continue;
        if (!selected || w>best || (w==best && mv>((chosen>>10)&1023)*50))
            { selected=i+1;chosen=p;best=w; }
    }
    if (!selected) return SwDockUnsupported;
    unsigned mv=((chosen>>10)&1023)*50,ma=(chosen&1023)*10;
    unsigned reserve=(mv>5000?4500000u:2500000u)/mv;
    unsigned budget=ma>reserve?ma-reserve:0;
    unsigned cap=mv==5000||mv==9000?2000:mv==12000?1500:1200;
    static const unsigned limits[]={100,150,500,900,1200,1500,2000,3000};
    (void)board; /* All DP-capable boards have the same fixed source limits. */
    if (budget>cap) budget=cap;
    unsigned actual=0;for (unsigned i=0;i<sizeof(limits)/sizeof(limits[0]);++i)
        if (limits[i]<=budget) actual=limits[i];
    if (!actual) return SwDockUnsupported;
    d->pdo=chosen;d->input_ma=actual;d->drd=(first&(1u<<25))!=0;
    d->rdo=(selected<<28)|(1u<<26)|((actual/10)<<10)|(chosen&1023);
    return 0;
}
static inline int32_t SwDockBegin(SWDOCK_STATE *d,const SWDOCK_IO *io,
                                  unsigned board,uint16_t status,uint64_t now)
{
    uint16_t dp;int32_t s;unsigned lanes=SwDockBoardLanes(board);
    if (!lanes) return SwDockUnsupported;
    if (!(status&0x80) || (status&0x2003)) return SwDockBusy;
    s=SwDockRead16(io,0x18,&dp);if(s)return s;
    if (dp&0x8000) return SwDockBusy; /* inherited DP belongs to another epoch */
    uint32_t epoch=d->epoch+1;memset(d,0,sizeof(*d));d->epoch=epoch?epoch:1;
    d->max_lanes=lanes;d->side=(status>>11)&1;
    if (status&0x1000) {
        if (((status>>8)&3)!=2) return SwDockUnsupported;
        return SwDockSend(d,io,SwDockIdentity,now);
    }
    uint8_t v[29],rdo[5]={4,0,0,0,0};
    s=io->read(io->context,0x08,v,sizeof(v));if(s)return SwDockFail(d,s);
    s=SwDockSelectPdo(d,board,v);if(s)return SwDockFail(d,s);
    SwDockPut32(rdo+1,d->rdo);
    s=io->write(io->context,0x30,rdo,sizeof(rdo));if(s)return SwDockFail(d,s);
    return SwDockCommand(d,io,0x0707,SwDockContract,now);
}
static inline void SwDockStopped(SWDOCK_STATE *d)
{
    uint32_t epoch=d->epoch+1;int32_t error=d->error;
    memset(d,0,sizeof(*d));d->epoch=epoch?epoch:1;d->error=error;
}
static inline int32_t SwDockAfterExit(SWDOCK_STATE *d,const SWDOCK_IO *io,uint16_t status,uint64_t now)
{
    d->dp_owned=0;
    if (d->nd_entered && (status&0x80)) return SwDockSend(d,io,SwDockExitNintendo,now);
    SwDockStopped(d);return 0;
}
static inline int32_t SwDockStopStep(SWDOCK_STATE *d,const SWDOCK_IO *io,
                                     uint16_t alerts,uint16_t status,uint64_t now)
{
    d->configured=d->hub_ready=0;
    if (!d->owned) {SwDockStopped(d);return 0;}
    if (d->stopping && d->phase==SwDockFailed) d->stopping=0;
    if (!d->stopping) {
        d->stopping=1;
        if (status&0x2000) return SwDockCommand(d,io,0x0101,SwDockAbort,now);
        if (d->dp_owned) return SwDockCommand(d,io,0x3b3b,SwDockExitDp,now);
        return SwDockAfterExit(d,io,status,now);
    }
    if (now>=d->deadline) return SwDockTimeout; /* keep the owner for retry */
    if (status&0x2000) return 0;
    if (d->phase==SwDockAbort) {
        /* Busy deassertion confirms that the command slot is quiescent. */
        if (d->dp_owned) return SwDockCommand(d,io,0x3b3b,SwDockExitDp,now);
        return SwDockAfterExit(d,io,status,now);
    }
    if (d->phase==SwDockExitDp && (alerts&4)) {
        uint16_t dp;int32_t s=SwDockRead16(io,0x18,&dp);if(s)return s;
        if (dp&0x8000) return SwDockProtocol;
        if ((status&0x70) && (status&0x80)) return SwDockProtocol;
        return SwDockAfterExit(d,io,status,now);
    }
    if (d->message==SwDockExitNintendo) {
        if (!(status&0x80)) {SwDockStopped(d);return 0;}
        if (d->phase==SwDockVdm && (alerts&0x800))
            return SwDockCommand(d,io,0x1616,SwDockAccept,now);
        if (d->phase==SwDockAccept && (alerts&4)) {
            uint8_t v[29];int32_t s=io->read(io->context,0x50,v,sizeof(v));if(s)return s;
            if ((status&0x70) || !SwDockAck(v,4,5,1,0x057e)) return SwDockProtocol;
            SwDockStopped(d);
        }
    }
    return 0;
}
static inline int32_t SwDockConfigure(SWDOCK_STATE *d,const SWDOCK_IO *io,uint64_t now)
{
    uint8_t v[5],cfg[5]={4,6,0,0,0};int32_t s=io->read(io->context,0x50,v,sizeof(v));
    if(s)return SwDockFail(d,s);
    if(v[0]!=4)return SwDockFail(d,SwDockProtocol);
    unsigned available=(d->nintendo||(v[1]&0x40))?v[3]:v[2];
    unsigned pin=d->max_lanes==4?4:8;
    if (!(available&pin)) pin=pin==4?8:4;
    if (!(available&pin)) return SwDockFail(d,SwDockUnsupported);
    /* Nintendo reports plug but uses the receptacle byte. */
    cfg[d->nintendo?3:2]=(uint8_t)pin;
    d->lanes=pin==4?4:2;if(d->lanes>d->max_lanes)d->lanes=d->max_lanes;
    s=io->write(io->context,0x60,cfg,sizeof(cfg));if(s)return SwDockFail(d,s);
    return SwDockCommand(d,io,0x3636,SwDockConfigureDp,now);
}
static inline int32_t SwDockReply(SWDOCK_STATE *d,const SWDOCK_IO *io,uint64_t now)
{
    uint8_t v[29];int32_t s=io->read(io->context,0x50,v,sizeof(v));if(s)return SwDockFail(d,s);
    switch(d->message) {
    case SwDockIdentity:
        if(!SwDockAck(v,16,1,0,0xff00))break;
        d->nintendo=((SwDockLe32(v+5)>>27)&7)==5 && v[5]==0x7e && v[6]==5 && v[15]==3 && v[16]==0x20;
        return SwDockSend(d,io,d->nintendo?SwDockEnterNintendo:SwDockSvid,now);
    case SwDockSvid:
        if(!SwDockAck(v,8,2,0,0xff00))break;
        for(unsigned i=5;i+1<=v[0];i+=2) if(v[i]==1&&v[i+1]==0xff)
            return SwDockSend(d,io,SwDockMode,now);
        return SwDockFail(d,SwDockUnsupported);
    case SwDockMode:
        if(!SwDockAck(v,8,3,0,0xff01)||(v[5]&5)!=5)break;
        d->dp_owned=1;d->not_before=now+100;
        return SwDockCommand(d,io,0x3131,SwDockEnterDp,now);
    case SwDockEnterNintendo:
        if(!SwDockAck(v,4,4,1,0x057e))break;
        d->nd_entered=d->dp_owned=1;d->not_before=now+100;
        return SwDockCommand(d,io,0x3131,SwDockEnterDp,now);
    case SwDockQueryNintendo:
        if(!SwDockNintendoReply(v,12,0x16))break;
        d->old_hub=(v[11]&2)!=0;
        return SwDockSend(d,io,SwDockLed,now);
    case SwDockLed:
        if(!SwDockNintendoReply(v,8,1))break;
        d->phase=SwDockHubDelay;d->not_before=now+500;d->deadline=now+5000;return 0;
    case SwDockHub:
        if(!SwDockNintendoReply(v,8,0x20))break;
        if(v[5]&1) {
            if(d->retries++>=10)return SwDockFail(d,SwDockTimeout);
            d->phase=SwDockHubRetry;d->not_before=now+250;d->deadline=now+5000;return 0;
        }
        /* Old dock firmware requires a USB device role; this host-only
         * XUSB profile cannot claim that hub as working. DP can still work. */
        d->hub_ready=!d->old_hub;d->phase=SwDockReady;return 0;
    default:break;
    }
    return SwDockFail(d,SwDockProtocol);
}
static inline int32_t SwDockTick(SWDOCK_STATE *d,const SWDOCK_IO *io,unsigned board,
                                 uint16_t alerts,uint16_t status,uint64_t now,int stop)
{
    if(!SwDockBoardLanes(board))return SwDockUnsupported;
    if(stop||d->stopping)return SwDockStopStep(d,io,alerts,status,now);
    if(!(status&0x80))return SwDockStopStep(d,io,alerts,status,now);
    if((status&3)||(alerts&3))return SwDockFail(d,SwDockProtocol);
    if(d->phase==SwDockIdle)return SwDockBegin(d,io,board,status,now);
    if(d->phase==SwDockFailed)return d->error;
    if(d->side!=((status>>11)&1))return SwDockFail(d,SwDockProtocol);
    if(d->phase==SwDockReady) {
        if(((status>>8)&3)!=2)return SwDockFail(d,SwDockProtocol);
        return SwDockRead16(io,0x18,&d->dp_status);
    }
    if(now>=d->deadline)return SwDockFail(d,SwDockTimeout);
    if(status&0x2000)return 0;
    if((alerts&4)&&(status&0x70))return SwDockFail(d,SwDockProtocol);
    switch(d->phase) {
    case SwDockContract:
        if(alerts&0x1000) {
            uint8_t p[5],r[5];int32_t s=io->read(io->context,0x28,p,5);
            if(!s)s=io->read(io->context,0x2b,r,5);if(s)return SwDockFail(d,s);
            if(p[0]!=4||r[0]!=4||SwDockLe32(p+1)!=d->pdo||
               (SwDockLe32(r+1)&0x7bffffffu)!=(d->rdo&0x7bffffffu))return SwDockFail(d,SwDockProtocol);
            return SwDockCommand(d,io,0x0505,SwDockPowerReady,now);
        }break;
    case SwDockPowerReady:
        if(alerts&4) {
            if(((status>>8)&3)==2)return SwDockSend(d,io,SwDockIdentity,now);
            if(((status>>8)&3)!=1||!d->drd)return SwDockFail(d,SwDockUnsupported);
            return SwDockCommand(d,io,0x1818,SwDockSwap,now);
        }break;
    case SwDockSwap:
        if(alerts&4) {
            if(((status>>8)&3)!=2)return SwDockFail(d,SwDockProtocol);
            return SwDockSend(d,io,SwDockIdentity,now);
        }break;
    case SwDockVdm:
        if(alerts&0x800)return SwDockCommand(d,io,0x1616,SwDockAccept,now);
        break;
    case SwDockAccept:if(alerts&4)return SwDockReply(d,io,now);break;
    case SwDockEnterDp:
        /* Preserve an early completion across the source's 100 ms settle. */
        if(alerts&4)d->dp_status=1;
        if(d->dp_status&&now>=d->not_before){d->dp_status=0;return SwDockConfigure(d,io,now);}break;
    case SwDockConfigureDp:
        if(alerts&4) {
            d->configured=1;
            if(d->nintendo)return SwDockSend(d,io,SwDockQueryNintendo,now);
            d->phase=SwDockReady;
        }break;
    case SwDockHubDelay:case SwDockHubRetry:
        if(now>=d->not_before)return SwDockSend(d,io,SwDockHub,now);break;
    default:return SwDockFail(d,SwDockProtocol);
    }
    return 0;
}
#endif
