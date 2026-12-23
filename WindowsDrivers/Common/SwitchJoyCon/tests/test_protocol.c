/* Pinned wired protocol against byte-stream/controller substitutes. */
#include "../joycon_protocol.h"
#include <assert.h>
#include <stdio.h>
static unsigned send(JC_LINK *j,uint64_t now,uint8_t *p)
{unsigned n=0;assert(JcNext(j,now,p,&n)==JcSend&&n);JcSent(j,now,true);return n;}
static void ack(JC_LINK *j,uint8_t cmd,uint8_t sub,uint8_t status,const uint8_t *data,unsigned n,uint64_t now)
{uint8_t p[JcMaxTx];unsigned size=JcPacket(p,cmd,sub,data,n);assert(size);p[1]=0x81;p[9]=status;(void)JcFrame(j,p,size,now);}
static void pair(uint8_t *p,unsigned x,unsigned y)
{p[0]=(uint8_t)x;p[1]=(uint8_t)((x>>8)|((y&15)<<4));p[2]=(uint8_t)(y>>4);}
static void spi(JC_LINK *j,const uint8_t *data,unsigned n,uint64_t now)
{uint8_t p[32]={0x21};p[13]=0x80;p[14]=0x10;JcPut32(p+15,JcCalAddress(j));p[19]=(uint8_t)n;memcpy(p+20,data,n);ack(j,0x92,0,0,p,20+n,now);}
static void init_link(JC_LINK *j,bool left)
{
    uint8_t p[JcMaxTx],info[7]={left?1:2};JcBegin(j,left,0);
    assert(send(j,0,p)==4&&!memcmp(p,"\xa1\xa2\xa3\xa4",4));
    assert(send(j,4,p)==12);
    static const uint8_t handshake[]={0x19,1,3,7,0,0xa5,2,1,0x7e,0,0,0};
    assert(!memcmp(p,handshake,sizeof(handshake)));
    ack(j,0xa5,2,0,NULL,0,4);assert(j->phase==JcInfo);
    assert(send(j,4,p)==12&&p[11]==0x24);ack(j,0x94,1,0,info,7,4);assert(j->phase==JcBaud);
    static const uint8_t high[]={0x19,1,3,15,0,0x91,0x20,8,0,0,0xbd,0xb1,0xc0,0xc6,0x2d,0,0,0,0,0};
    assert(send(j,4,p)==20&&!memcmp(p,high,20));ack(j,0x94,0x20,0,NULL,0,4);
    unsigned n=0;assert(JcNext(j,4,p,&n)==JcSpeed3M&&!n);JcBaudApplied(j,4,true);
    assert(send(j,4,p)==12&&p[11]==0x0e);ack(j,0x94,0x10,0,NULL,0,4);assert(j->phase==JcDisconnect);
    ack(j,0x94,0x11,15,NULL,0,4);assert(j->phase==JcConnect);
    assert(send(j,4,p)==12&&p[11]==0x3d);ack(j,0x94,0x10,0,NULL,0,4);
    assert(send(j,4,p)==16&&p[10]==0x12&&p[11]==0xa6);ack(j,0x94,0x12,0,NULL,0,4);
    assert(j->phase==JcUserMagic&&!j->sample);
}
int main(void)
{
    JC_LINK links[2];uint8_t p[JcMaxTx],cal[9];unsigned controls=0;
    for(unsigned side=0;side<2;++side) {
        JC_LINK *j=&links[side];init_link(j,side==0);send(j,5,p);
        assert(p[22]==0x10&&JcLe32(p+23)==(side?0x801b:0x8010)&&p[27]==2);
        uint8_t magic[]={0xb2,0xa1};spi(j,magic,2,6);assert(j->phase==JcUserCal);
        unsigned center=side?0:3,lo=side?3:6,hi=side?6:0;
        pair(cal+center,2000,2100);pair(cal+lo,800,700);pair(cal+hi,1000,900);
        send(j,6,p);spi(j,cal,9,7);assert(j->phase==JcReportMode&&j->calibration==JcCalUser);
        assert(j->cal[0].min==1200&&j->cal[0].max==3000&&j->cal[1].min==1400);
        send(j,7,p);uint8_t report[15]={0x21};report[13]=0x80;report[14]=3;
        ack(j,0x92,0,0,report,sizeof(report),8);assert(j->phase==JcRead&&j->sample);
        uint8_t input[12]={0x30};uint32_t buttons=side?(1u<<2)|(1u<<12):(1u<<17)|(1u<<22);
        input[3]=(uint8_t)buttons;input[4]=(uint8_t)(buttons>>8);input[5]=(uint8_t)(buttons>>16);
        pair(input+(side?9:6),3000,1400);ack(j,0x92,0,0,input,sizeof(input),9);
        assert(j->axis[0]==32767&&j->axis[1]==32767&&j->buttons==buttons);++controls;
    }
    JC_PAD pad;JcCombine(&links[0],&links[1],&pad);
    assert((pad.buttons&((1u<<0)|(1u<<4)|(1u<<12)))==((1u<<0)|(1u<<4)|(1u<<12))&&pad.hat==0);
    for(unsigned i=0;i<4;++i)assert(pad.axis[i]==32767);
    unsigned n;assert(JcNext(&links[0],1810,p,&n)==JcReconnect&&!links[0].sample);
    JcCombine(&links[0],&links[1],&pad);assert(pad.hat==8&&!pad.axis[0]&&!pad.axis[1]&&(pad.buttons&1));
    init_link(&links[0],true);uint64_t now=4;
    while(links[0].phase!=JcReportMode) {send(&links[0],now,p);now=links[0].due;assert(now<=7000);}
    assert(links[0].calibration==JcCalDefault&&links[0].cal[0].min==1024&&links[0].cal[0].center==2048);
    assert(JcAxis(&links[0].cal[0],0)==-32767&&JcAxis(&links[0].cal[0],4095)==32767);
    memset(cal,255,sizeof(cal));assert(!JcCalibration(&links[0],cal,JcCalUser));
    JC_LINK j;JcBegin(&j,true,0);JcSent(&j,0,false);assert(j.phase==JcFailed&&!j.sample);
    init_link(&j,true);send(&j,5,p);uint8_t absent[2]={0};spi(&j,absent,2,6);assert(j.phase==JcFactoryCal);
    pair(cal,900,800);pair(cal+3,2000,2100);pair(cal+6,700,600);send(&j,6,p);spi(&j,cal,9,7);
    assert(j.calibration==JcCalFactory&&j.phase==JcReportMode);
    uint8_t raw[256]={0x19,0x81,3,7,0,0xa5};
    for(unsigned size=0;size<12;++size){assert(!JcFrame(&j,raw,size,0));++controls;}
    JC_STREAM stream={0};unsigned frames=0;
    for(unsigned junk=0;junk<256;++junk){memset(&stream,0,sizeof(stream));(void)JcPush(&stream,(uint8_t)junk);
        for(unsigned i=0;i<12;++i)frames+=JcPush(&stream,raw[i]);++controls;}
    assert(frames==256);
    for(unsigned size=0;size<65536;++size) {
        memset(&stream,0,sizeof(stream));raw[3]=(uint8_t)size;raw[4]=(uint8_t)(size>>8);
        for(unsigned i=0;i<5;++i)assert(!JcPush(&stream,raw[i]));
        assert(stream.used==(size>=7&&size<=JcMaxPacket-5?5u:0u));
    }
    for(unsigned byte=0;byte<256;++byte){memset(&stream,0,sizeof(stream));for(unsigned i=0;i<1024;++i)(void)JcPush(&stream,(uint8_t)byte);}
    printf("PASS: wired Joy-Con source command bytes, ACK/baud ordering, user/factory/default calibration, paired HID input and neutral reconnect, %u controls plus all 65536 frame lengths and stream bounds (host only)\n",controls);
}
