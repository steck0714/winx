/* SPDX-License-Identifier: GPL-2.0-only
 * SOR1/DP pad rail on SwitchFan's existing MAX77620 SPB target.
 * Switchroot cf785c4 DTS: LDO8 Icosa=1.05 V/100 us, Iowa/Aula=1 V/50 us;
 * disable ramp 4000 us. Hekate 8e1392d max7762x: 0.8 V + code*50 mV,
 * LDO CFG[7:6]=normal, CFG2[3]=power-good, SD3 STATSD[4]=not-good.
 * Shared 1.8 V SD3 and 3.3 V GPIO3 are checked, never reprogrammed here.
 * Caller holds the same passive lock as the GPU bridge and validates board.
 */
#define DP_RAIL_QUERY 0x110u
#define DP_RAIL_CLAIM 0x111u
#define DP_RAIL_ENABLE 0x112u
#define DP_RAIL_RELEASE 0x113u
#define DP_SHARED_READ 0x114u
#define DP_SHARED_LEVEL2 0x115u
#define DP_RAIL_MAGIC 0x4450524cu
#define DP_RAIL_ABI 0x00010001u
#define DP_RAIL_ACK 0x80000000u
#define DP_RAIL_OWNED 1u
#define DP_RAIL_ISOLATED 4u
#define DP_RAIL_SHARED_IO 8u

static struct {
    BOOLEAN owned,changed,enabled,level2_changed;
    ULONG sequence,token,board;
    ULONG level2;
    UCHAR cfg,fps;
    WDFIOTARGET target;
} g_dpRail;

/* The first CAR page is already used by the CPU-clock provider. Do not
 * assign a second overlapping KMD resource. Expose only the display's
 * required readonly words and its one SLCG override bit, under this lock.
 * HPD reads inspect the firmware's SFIO handoff; never write GpioClx pins. */
static BOOLEAN SwDpLevel2Write(ULONG value)
{
    PHYSICAL_ADDRESS address;address.QuadPart=0x600060f8ULL;
    volatile ULONG *reg=MmMapIoSpace(address,sizeof(*reg),MmNonCached);
    if(!reg)return FALSE;
    ULONG old=READ_REGISTER_ULONG((PULONG)reg),after=MAXULONG;
    if(old!=MAXULONG){
        WRITE_REGISTER_ULONG((PULONG)reg,(old&~4u)|(value&4u));
        after=READ_REGISTER_ULONG((PULONG)reg);
    }
    MmUnmapIoSpace((PVOID)reg,sizeof(*reg));
    return after!=MAXULONG&&(after&4u)==(value&4u);
}
static NTSTATUS SwDpSharedRequest(ULONG board,BRIDGE_REQUEST *r)
{
    if(!g_dpRail.owned||g_dpRail.board!=board||r->write!=g_dpRail.token)
        return STATUS_INVALID_DEVICE_STATE;
    if(r->reg==DP_SHARED_READ){
        switch(r->address){case 0x60006004:case 0x60006010:case 0x60006018:
        case 0x60006028:case 0x60006030:case 0x60006050:case 0x60006080:case 0x60006084:
        case 0x600060a0:case 0x600060f8:case 0x7000319c:case 0x6000d700:{
            ULONG value;
            if(!BridgeReadWord(r->address,&value))return STATUS_IO_DEVICE_ERROR;
            r->value=value;return STATUS_SUCCESS;}
        default:return STATUS_INVALID_PARAMETER;}
    }
    if(r->reg!=DP_SHARED_LEVEL2||r->address!=0x600060f8||(r->value&~4u))return STATUS_INVALID_PARAMETER;
    if(!g_dpRail.level2_changed){
        if(!BridgeReadWord(r->address,&g_dpRail.level2))return STATUS_IO_DEVICE_ERROR;
        g_dpRail.level2_changed=TRUE;
    }
    return SwDpLevel2Write(r->value)?STATUS_SUCCESS:STATUS_IO_DEVICE_ERROR;
}

static BOOLEAN SwDpIsolated(VOID)
{
    ULONG l,x,y;
    /* Hekate clock.h and SoC DT: DISP2=L26, SOR1=X23, DPAUX1=Y15.
     * The KMD must detach and quiesce its display/AUX before asserting these
     * resets. This provider never resets a display behind its owner's back. */
    return BridgeReadWord(0x60006004ULL,&l)&&BridgeReadWord(0x6000628cULL,&x)&&
        BridgeReadWord(0x600062a4ULL,&y)&&(l&(1u<<26))&&(x&(1u<<23))&&(y&(1u<<15));
}
static NTSTATUS SwDpWrite(WDFIOTARGET target,UCHAR reg,UCHAR value)
{
    UCHAR bytes[2]={reg,value},check;
    WDF_MEMORY_DESCRIPTOR memory;WDF_REQUEST_SEND_OPTIONS options;ULONG_PTR written=0;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&memory,bytes,sizeof(bytes));
    WDF_REQUEST_SEND_OPTIONS_INIT(&options,WDF_REQUEST_SEND_OPTION_TIMEOUT);
    options.Timeout=WDF_REL_TIMEOUT_IN_MS(200);
    NTSTATUS status=WdfIoTargetSendWriteSynchronously(target,NULL,&memory,NULL,&options,&written);
    if(!NT_SUCCESS(status))return status;
    if(written!=sizeof(bytes))return STATUS_DEVICE_PROTOCOL_ERROR;
    status=SwFanReadReg(target,reg,&check);
    if(!NT_SUCCESS(status))return status;
    return check==value?STATUS_SUCCESS:STATUS_DEVICE_DATA_ERROR;
}
static VOID SwDpDelay(ULONG us)
{
    LARGE_INTEGER interval;interval.QuadPart=-(LONGLONG)us*10;
    KeDelayExecutionThread(KernelMode,FALSE,&interval);
}
static NTSTATUS SwDpSupplies(WDFIOTARGET target)
{
    UCHAR sd3,stat,gpio,ame;NTSTATUS s=SwFanReadReg(target,0x19,&sd3);
    if(NT_SUCCESS(s))s=SwFanReadReg(target,0x14,&stat);
    if(NT_SUCCESS(s))s=SwFanReadReg(target,0x39,&gpio);
    if(NT_SUCCESS(s))s=SwFanReadReg(target,0x40,&ame);
    if(!NT_SUCCESS(s))return s;
    return (sd3&0xff)==96&&!(stat&0x10)&&(gpio&0x0a)==8&&!(ame&8)?
        STATUS_SUCCESS:STATUS_DEVICE_NOT_READY;
}
static NTSTATUS SwDpReleaseOwned(VOID)
{
    if(!g_dpRail.owned)return STATUS_SUCCESS;
    if(!SwDpIsolated())return STATUS_DEVICE_BUSY;
    if(g_dpRail.level2_changed&&!SwDpLevel2Write(g_dpRail.level2))return STATUS_IO_DEVICE_ERROR;
    if(g_dpRail.changed) {
        NTSTATUS s=SwDpWrite(g_dpRail.target,0x33,g_dpRail.cfg);
        if(!NT_SUCCESS(s))return s;
        if(!(g_dpRail.cfg&0xc0))SwDpDelay(4000);
        s=SwDpWrite(g_dpRail.target,0x4e,g_dpRail.fps);
        if(!NT_SUCCESS(s))return s;
    }
    g_dpRail.owned=g_dpRail.changed=g_dpRail.enabled=g_dpRail.level2_changed=FALSE;
    g_dpRail.target=NULL;return STATUS_SUCCESS;
}
static NTSTATUS SwDpRailRequest(WDFIOTARGET target,ULONG board,BRIDGE_REQUEST *r)
{
    UCHAR cfg,fps;NTSTATUS s;
    if(!target)return STATUS_NOT_SUPPORTED;
    if(board!=0&&board!=2&&board!=3)return STATUS_NOT_SUPPORTED;
    if(r->reg==DP_SHARED_READ||r->reg==DP_SHARED_LEVEL2)return SwDpSharedRequest(board,r);
    if(r->reg==DP_RAIL_QUERY&&!r->write&&r->address==DP_RAIL_MAGIC) {
        s=SwFanReadReg(target,0x33,&cfg);if(NT_SUCCESS(s))s=SwFanReadReg(target,0x4e,&fps);
        if(!NT_SUCCESS(s))return s;
        r->address=DP_RAIL_ACK|DP_RAIL_SHARED_IO|(g_dpRail.owned?DP_RAIL_OWNED:0)|(SwDpIsolated()?DP_RAIL_ISOLATED:0);
        r->write=(g_dpRail.sequence<<16)|g_dpRail.token;
        r->value=(board<<16)|((ULONG)fps<<8)|cfg;return STATUS_SUCCESS;
    }
    if(r->reg==DP_RAIL_CLAIM&&r->write==1&&r->value==DP_RAIL_ABI&&r->address&&r->address<=0xffff) {
        if(g_dpRail.owned||!SwDpIsolated())return STATUS_DEVICE_BUSY;
        s=SwDpSupplies(target);if(!NT_SUCCESS(s))return s;
        s=SwFanReadReg(target,0x33,&cfg);if(NT_SUCCESS(s))s=SwFanReadReg(target,0x4e,&fps);
        if(!NT_SUCCESS(s))return s;
        /* Do not lower/reinterpret an inherited active rail at another voltage. */
        if((cfg&0xc0)&&(cfg&0x3f)!=(board==0?5:4))return STATUS_DEVICE_CONFIGURATION_ERROR;
        g_dpRail.sequence=(g_dpRail.sequence+1)&0xffffu;
        if(!g_dpRail.sequence)g_dpRail.sequence=1;
        if(g_dpRail.sequence<r->address)g_dpRail.sequence=r->address;
        g_dpRail.token=g_dpRail.sequence;g_dpRail.cfg=cfg;g_dpRail.fps=fps;
        g_dpRail.target=target;g_dpRail.board=board;g_dpRail.owned=TRUE;
        g_dpRail.changed=g_dpRail.enabled=g_dpRail.level2_changed=FALSE;r->address=DP_RAIL_ACK|g_dpRail.token;
        return STATUS_SUCCESS;
    }
    if((r->reg==DP_RAIL_ENABLE||r->reg==DP_RAIL_RELEASE)&&r->write==1&&r->address==0x3c&&!(r->value&0xffff)) {
        if((r->value>>16)!=g_dpRail.token)return STATUS_INVALID_DEVICE_STATE;
        if(r->reg==DP_RAIL_RELEASE)return SwDpReleaseOwned();
        if(!g_dpRail.owned||g_dpRail.target!=target||g_dpRail.board!=board)return STATUS_INVALID_DEVICE_STATE;
        if(g_dpRail.enabled)return STATUS_SUCCESS;
        if(!SwDpIsolated())return STATUS_DEVICE_BUSY;
        s=SwDpSupplies(target);if(!NT_SUCCESS(s))return s;
        g_dpRail.changed=TRUE;
        /* Only FPS source and LDO8 are owned. Existing FPS timing slots stay
         * unchanged while FPS is disabled, and the complete snapshot returns. */
        s=SwDpWrite(target,0x4e,(UCHAR)(g_dpRail.fps|0xc0));if(!NT_SUCCESS(s))return s;
        s=SwDpWrite(target,0x33,(UCHAR)(0xc0|(board==0?5:4)));if(!NT_SUCCESS(s))return s;
        SwDpDelay(board==0?100:50);
        s=SwFanReadReg(target,0x34,&cfg);if(!NT_SUCCESS(s))return s;
        if(!(cfg&8))return STATUS_DEVICE_NOT_READY;
        g_dpRail.enabled=TRUE;return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}
