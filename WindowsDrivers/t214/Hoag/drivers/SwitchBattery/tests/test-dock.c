/* CPU protocol/peer model. No Windows or physical docking acceptance. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/usb_pd.h"
#include "../src/bm92_dock.h"
typedef struct {
    uint8_t regs[256][29];
    uint8_t trace[256][31];unsigned count,ops,fail_at,after;
} MODEL;
static int32_t read_reg(void *c,uint8_t reg,uint8_t *b,uint32_t n)
{
    MODEL *m=c;assert(n<=29);
    if(++m->ops==m->fail_at)return -99;
    memcpy(b,m->regs[reg],n);return 0;
}
static int32_t write_reg(void *c,uint8_t reg,const uint8_t *b,uint32_t n)
{
    MODEL *m=c;assert(n<=29&&m->count<256);
    int f=++m->ops==m->fail_at;
    if(!f||m->after){memcpy(m->regs[reg],b,n);m->trace[m->count][0]=reg;m->trace[m->count][1]=(uint8_t)n;memcpy(m->trace[m->count++]+2,b,n);}
    return f?-99:0;
}
static MODEL m;static SWDOCK_STATE d;static SWDOCK_IO io;
static uint64_t now;static unsigned board;static uint16_t s1;
static uint32_t fixed_pdo(unsigned mv,unsigned ma){return ((mv/50)<<10)|(ma/10);}
static void init(unsigned b,int source)
{
    memset(&m,0,sizeof(m));memset(&d,0,sizeof(d));io=(SWDOCK_IO){&m,read_reg,write_reg};now=100;board=b;
    s1=(uint16_t)(0x80|0x200|(source?0x1000:0x4400));
    m.regs[8][0]=8;SwDockPut32(m.regs[8]+1,fixed_pdo(5000,500)|(1u<<25));
    SwDockPut32(m.regs[8]+5,fixed_pdo(15000,2600));
}
static unsigned fault_controls;
static int32_t tick(unsigned a)
{
    MODEL before=m;SWDOCK_STATE old=d;
    int32_t result=SwDockTick(&d,&io,board,(uint16_t)a,s1,now,0);
    MODEL after=m;SWDOCK_STATE updated=d;
    if(!before.fail_at&&result==0)for(unsigned effect=0;effect<2;++effect)
        for(unsigned at=before.ops+1;at<=after.ops;++at){
            m=before;d=old;m.fail_at=at;m.after=effect;
            int32_t failure=SwDockTick(&d,&io,board,(uint16_t)a,s1,now,0);
            assert(failure<0);
            if(!old.configured)assert(!d.configured);
            if(old.owned)assert(d.owned);
            for(unsigned t=before.count;t<m.count;++t)
                if(m.trace[t][0]==5)assert(d.owned);
            ++fault_controls;
        }
    m=after;d=updated;return result;
}
static void cmd(unsigned want){assert(m.regs[5][0]==(want&255)&&m.regs[5][1]==(want>>8));}
static void packet(unsigned size,unsigned command,unsigned pos,unsigned svid)
{
    memset(m.regs[0x50],0,29);uint8_t *v=m.regs[0x50];v[0]=(uint8_t)size;v[1]=(uint8_t)(0x40|command);v[2]=(uint8_t)(0x80|pos);v[3]=(uint8_t)svid;v[4]=(uint8_t)(svid>>8);
}
static void reply(void){assert(tick(0x800)==0);cmd(0x1616);assert(tick(4)==0);}
static void identity(int nintendo)
{
    packet(16,1,0,0xff00);
    if(nintendo){SwDockPut32(m.regs[0x50]+5,(5u<<27)|0x057e);SwDockPut32(m.regs[0x50]+13,0x20030000);}
    reply();
}
static void enter_dp(int nintendo,unsigned pins)
{
    if(nintendo){packet(4,4,1,0x057e);reply();}
    else {
        packet(8,2,0,0xff00);m.regs[0x50][5]=1;m.regs[0x50][6]=0xff;reply();
        packet(8,3,0,0xff01);m.regs[0x50][5]=5;reply();
    }
    cmd(0x3131);assert(d.dp_owned&&!d.configured);
    memset(m.regs[0x50],0,29);m.regs[0x50][0]=4;m.regs[0x50][2]=(uint8_t)pins;m.regs[0x50][3]=(uint8_t)pins;
    assert(tick(4)==0&&d.phase==SwDockEnterDp);now+=100;assert(tick(0)==0);cmd(0x3636);
    assert(!d.configured);m.regs[0x18][1]=0x80;assert(tick(4)==0&&d.configured);
}
static void ndreply(unsigned cmdno,unsigned len,int busy,int old)
{
    uint8_t *v=m.regs[0x50];memset(v,0,29);v[0]=(uint8_t)len;v[1]=0x40;v[3]=0x7e;v[4]=5;v[5]=(uint8_t)busy;v[6]=2;v[7]=(uint8_t)(cmdno+1);v[11]=(uint8_t)(old?2:0);reply();
}
static void stop(int nintendo)
{
    assert(SwDockTick(&d,&io,board,0,s1,now,1)==0);cmd(0x3b3b);
    assert(d.owned&&!d.configured);m.regs[0x18][1]=0;
    assert(SwDockTick(&d,&io,board,4,s1,now,1)==0);
    if(nintendo){assert(d.owned&&d.message==SwDockExitNintendo);packet(4,5,1,0x057e);assert(SwDockTick(&d,&io,board,0x800,s1,now,1)==0);assert(SwDockTick(&d,&io,board,4,s1,now,1)==0);}
    assert(!d.owned&&!d.configured&&d.phase==SwDockIdle);
}
static void sink_contract(void)
{
    assert(tick(0)==0);cmd(0x0707);assert(d.phase==SwDockContract);
    assert(d.input_ma==1200&&d.rdo==(2u<<28|1u<<26|120u<<10|260u));
    m.regs[0x28][0]=m.regs[0x2b][0]=4;SwDockPut32(m.regs[0x28]+1,d.pdo);SwDockPut32(m.regs[0x2b]+1,d.rdo);
    assert(tick(4)==0&&d.phase==SwDockContract); /* command done != contract */
    assert(tick(0x1000)==0);cmd(0x0505);assert(tick(4)==0);cmd(0x1111);
}
int main(void)
{
    init(SwBatLite,1);assert(tick(0)==SwDockUnsupported&&m.ops==0);
    for(unsigned b=0;b<4;++b)if(b!=SwBatLite){
        init(b,1);assert(tick(0)==0);identity(0);enter_dp(0,12);
        assert(d.lanes==(b==SwBatAula?4:2));assert(m.regs[0x60][2]==(b==SwBatAula?4:8));
        m.regs[0x18][0]=0x82;assert(tick(0)==0&&d.dp_status==0x8082);stop(0);
        assert(tick(0)==0&&d.owned); /* fresh protocol epoch, no stale ready */
    }
    for(unsigned b=0;b<4;++b)if(b!=SwBatLite)for(int old=0;old<2;++old){
        init(b,0);sink_contract();identity(1);assert(d.nintendo);enter_dp(1,12);
        assert(m.trace[m.count-3][0]==0x05); /* trace retained for review */
        ndreply(0x16,12,0,old);ndreply(1,12,0,0);
        assert(d.phase==SwDockHubDelay);now+=499;assert(tick(0)==0&&d.phase==SwDockHubDelay);
        now++;assert(tick(0)==0);ndreply(0x20,8,1,0);assert(d.phase==SwDockHubRetry);
        now+=250;assert(tick(0)==0);ndreply(0x20,8,0,0);
        assert(d.phase==SwDockReady&&d.hub_ready==!old);stop(1);
    }
    init(SwBatIowa,0);s1=(s1&~0x300)|0x100;assert(tick(0)==0);
    m.regs[0x28][0]=m.regs[0x2b][0]=4;SwDockPut32(m.regs[0x28]+1,d.pdo);SwDockPut32(m.regs[0x2b]+1,d.rdo);
    assert(tick(0x1000)==0);assert(tick(4)==0);cmd(0x1818);s1=(s1&~0x300)|0x200;assert(tick(4)==0);cmd(0x1111);
    init(SwBatIowa,1);s1|=0x2000;assert(tick(0)==SwDockBusy&&!d.owned&&m.ops==0);
    init(SwBatIowa,1);m.regs[0x18][1]=0x80;assert(tick(0)==SwDockBusy&&!d.owned&&m.count==0);
    init(SwBatIowa,1);assert(tick(0)==0);now+=5000;assert(tick(0)==SwDockTimeout&&d.owned&&!d.configured);
    assert(SwDockTick(&d,&io,board,0,s1|0x2000,now,1)==0);cmd(0x0101);assert(d.owned);
    assert(SwDockTick(&d,&io,board,0,s1,now,1)==0&&!d.owned);
    init(SwBatAula,1);assert(tick(0)==0);identity(0);enter_dp(0,8);assert(d.lanes==2);s1=0;assert(tick(8)==0&&d.owned&&!d.configured);m.regs[0x18][1]=0;assert(tick(4)==0&&!d.owned);
    /* Every byte length, truncated/oversized lists, non-fixed PDOs and an
     * inadequately powered dock: never overread or invent a power profile. */
    for(unsigned n=0;n<256;++n){init(SwBatIowa,0);m.regs[8][0]=(uint8_t)n;int32_t r=SwDockSelectPdo(&d,board,m.regs[8]);if(n<4||n>28||(n&3))assert(r==SwDockProtocol);}
    init(SwBatIowa,0);SwDockPut32(m.regs[8]+5,fixed_pdo(15000,2500));assert(SwDockSelectPdo(&d,board,m.regs[8])==SwDockUnsupported);
    for(unsigned n=0;n<256;++n){init(SwBatIowa,1);assert(tick(0)==0);packet(16,1,0,0xff00);m.regs[0x50][0]=(uint8_t)n;assert(tick(0x800)==0);int32_t r=tick(4);if(n<16||n>28||(n&3))assert(r==SwDockProtocol&&!d.configured);}
    /* Fault both before and after bus effects; a partially delivered
     * command keeps ownership, including STOP/EXIT failures. */
    for(unsigned after=0;after<2;++after)for(unsigned f=1;f<=3;++f){
        init(SwBatIowa,1);m.fail_at=f;m.after=after;assert(tick(0)<0);if(f==3)assert(d.owned);else assert(!d.owned);
    }
    for(unsigned after=0;after<2;++after){
        init(SwBatIowa,1);assert(tick(0)==0);identity(0);enter_dp(0,12);m.fail_at=m.ops+1;m.after=after;
        assert(SwDockTick(&d,&io,board,0,s1,now,1)<0&&d.owned&&!d.configured);
        m.fail_at=0;assert(SwDockTick(&d,&io,board,0,s1,now,1)==0);cmd(0x3b3b);
        m.regs[0x18][1]=0;assert(SwDockTick(&d,&io,board,4,s1,now,1)==0&&!d.owned);
    }
    printf("Faulted register-step controls: %u\n",fault_controls);
    puts("BM92 dock: source/sink, RDO/PS_RDY/DR_SWAP, generic/Nintendo VDM, 2/4 lanes, hub retry, unplug/stop, malformed lengths, inherited owner and partial I/O faults PASS (CPU model)");
    return 0;
}
