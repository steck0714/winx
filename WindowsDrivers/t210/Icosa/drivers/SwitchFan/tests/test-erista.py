#!/usr/bin/env python3
"""Run the production Icosa rail owner and dispatcher with modeled PMIC/SPB I/O."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1] / 'src'
source = (root/'erista_spb.h').read_text()
request = source[source.index('static NTSTATUS EristaRequest('):source.index('static NTSTATUS SwFanGpuRequest(')]
shim = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef uint8_t UCHAR;
typedef uint32_t ULONG;
typedef uint64_t ULONGLONG;
typedef int32_t NTSTATUS;
typedef bool BOOLEAN;
typedef void VOID;
typedef void *PVOID;
typedef struct {int64_t QuadPart;} PHYSICAL_ADDRESS, LARGE_INTEGER;
#define TRUE true
#define FALSE false
#define MAXULONG UINT32_MAX
#define KernelMode 0
#define MmNonCached 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_INVALID_DEVICE_STATE (-1)
#define STATUS_IO_DEVICE_ERROR (-2)
#define STATUS_DEVICE_BUSY (-3)
#define STATUS_INVALID_PARAMETER (-4)
#define STATUS_ACCESS_DENIED (-5)
#define STATUS_DEVICE_NOT_READY (-6)
#define STATUS_NOT_SUPPORTED (-7)
#define BRIDGE_QUERY_ADDRESS 0x100u
#define BRIDGE_REPORT_GPU_STATUS 0x107u
#define TMP451_REMOTE 1
#define DP_RAIL_QUERY 0x110u
#define DP_RAIL_RELEASE 0x113u
#define DP_SHARED_LEVEL2 0x115u
static ULONG hidrev=0x2110, odm4=4, reset=0x1000000, clamp=1, pllp=0x48000000;
static UCHAR pmic[256], system_pmic[256];
static ULONG writes, delays;
static int fail_reg=-1, fail_address=-1;
static bool fail_read, fail_write;
static int sensor;
typedef struct {void *GpuPmic,*SystemPmic,*Sensor;BOOLEAN Stopping;} DEVICE, *PSWFAN_DEVICE;
static PSWFAN_DEVICE g_EristaDevice;
typedef struct {ULONG address,reg,write,value;} BRIDGE_REQUEST;
static volatile ULONG *MmMapIoSpace(PHYSICAL_ADDRESS a,ULONG size,int cache) {
    assert(size==4 && !cache);
    switch(a.QuadPart) {
    case 0x70000804: return &hidrev;
    case 0x7000f9d8: return &odm4;
    case 0x6000628c: return &reset;
    case 0x7000e6d4: return &clamp;
    case 0x600060a0: return &pllp;
    default: assert(false); return NULL;
    }
}
static void MmUnmapIoSpace(void *p,ULONG n) {(void)p;assert(n==4);}
static void KeDelayExecutionThread(int m,bool a,LARGE_INTEGER *t) {
    assert(!m && !a && t->QuadPart==-600000);++delays;
}
static BOOLEAN PmicReadRetry(UCHAR a,UCHAR r,UCHAR *v) {
    assert(a==0x1c || a==0x3c);
    if(fail_read && a==fail_address && r==fail_reg)return false;
    *v=(a==0x1c?pmic:system_pmic)[r];return true;
}
static BOOLEAN PmicWriteRetry(UCHAR a,UCHAR r,UCHAR v) {
    assert(a==0x1c || a==0x3c);++writes;
    if(fail_write && a==fail_address && r==fail_reg)return false;
    (a==0x1c?pmic:system_pmic)[r]=v;return true;
}
static NTSTATUS SwFanReadReg(void *target,UCHAR r,UCHAR *v) {
    assert(target && r==1);*v=(UCHAR)sensor;return sensor<0?STATUS_IO_DEVICE_ERROR:STATUS_SUCCESS;
}
static void SwFanTrace(const void *n,ULONG v) {(void)n;(void)v;}
/* This fixture retains GPU-only controls. The real common DP owner is
 * executed separately by tests/test-dp-rail.c and target-built in this provider. */
static NTSTATUS SwDpRailRequest(void *target,ULONG b,BRIDGE_REQUEST *r){(void)target;(void)b;(void)r;return STATUS_NOT_SUPPORTED;}
'''
tests = r'''
static DEVICE dev={(void*)1,(void*)2,(void*)3,FALSE};
static NTSTATUS req(ULONG a,ULONG r,ULONG w,ULONG v) {
    BRIDGE_REQUEST op={a,r,w,v};return EristaRequest(&dev,&op);
}
static ULONG claim(void) {
    BRIDGE_REQUEST op={7,RAIL_CLAIM,1,RAIL_ABI};
    assert(EristaRequest(&dev,&op)==STATUS_SUCCESS && (op.address&RAIL_ACK));
    return op.address&0xffff;
}
static void snapshot(void) {
    memset(&g_gpuRail,0,sizeof(g_gpuRail));
    pmic[0]=0x10;pmic[1]=0x91;pmic[2]=0xa2;pmic[3]=0xcf;
    system_pmic[0x3c]=0x04;system_pmic[0x40]=0xc5;
    writes=delays=0;fail_read=fail_write=false;reset=0x1000000;clamp=1;
}
static void restored(void) {
    assert(!g_gpuRail.owned && pmic[0]==0x10 && pmic[1]==0x91 && pmic[2]==0xa2 && pmic[3]==0xcf);
    assert(system_pmic[0x3c]==0x04 && (system_pmic[0x40]&0x40));
}
int main(void) {
    BRIDGE_REQUEST stopped={0};dev.Stopping=TRUE;
    assert(EristaRequest(&dev,&stopped)==STATUS_DEVICE_NOT_READY);dev.Stopping=FALSE;
    snapshot();
    BRIDGE_REQUEST q={RAIL_QUERY_MAGIC,BRIDGE_QUERY_ADDRESS,0,0};
    assert(EristaRequest(&dev,&q)==0 && q.value==0x1c && q.address==(RAIL_ACK|RAIL_ISOLATED) && !writes);
    hidrev=0x2120;assert(req(0,0x100,0,0)==STATUS_NOT_SUPPORTED && !writes);hidrev=0x2110;
    odm4=0;assert(req(0,0x100,0,0)==STATUS_NOT_SUPPORTED && !writes);odm4=4;
    assert(req(0x1c,0,1,63)==STATUS_ACCESS_DENIED && !writes);
    reset=0;assert(req(7,RAIL_CLAIM,1,RAIL_ABI)==STATUS_DEVICE_BUSY && !writes);reset=0x1000000;
    for(unsigned pass=0;pass<2;++pass) {
        ULONG token=claim();assert(!writes);
        assert(req(0x1c,0,1,63)==0 && req(0x1c,1,1,63)==0 && req(0x1c,0,1,0xbf)==0);
        assert(pmic[2]==0x90 && pmic[3]==0xad && system_pmic[0x3c]==9 && !(system_pmic[0x40]&0x40));
        ULONG n=writes;
        assert(req(0x1c,2,1,0)==STATUS_ACCESS_DENIED && req(0x1b,0,1,0)==STATUS_INVALID_PARAMETER && writes==n);
        reset=0;clamp=0;
        assert(req(0x1c,RAIL_RELEASE,1,token<<16)==STATUS_DEVICE_BUSY && g_gpuRail.owned && writes==n);
        assert(req(RAIL_HANDOFF_MAGIC|0x1c,BRIDGE_REPORT_GPU_STATUS,1,(token<<16)|RAIL_HANDOFF)==0);
        q=(BRIDGE_REQUEST){RAIL_QUERY_MAGIC,BRIDGE_QUERY_ADDRESS,0,0};
        assert(EristaRequest(&dev,&q)==0 && q.address==(RAIL_ACK|RAIL_CLAIMED|RAIL_HANDOFF));
        reset=0x1000000;clamp=1;
        assert(req(0x1c,RAIL_RELEASE,1,(token+1)<<16)==STATUS_INVALID_DEVICE_STATE && g_gpuRail.owned);
        system_pmic[0x40]^=2; /* An unrelated GPIO mux changed after our snapshot. */
        assert(req(0x1c,RAIL_RELEASE,1,token<<16)==0);restored();
        assert(system_pmic[0x40]==0xc7 && delays==2);
        n=writes;assert(req(0x1c,RAIL_RELEASE,1,token<<16)==0 && writes==n);
        snapshot();
    }
    /* Every snapshot read failure is non-mutating. Every prepare/restore write
       failure retains the owner and its original snapshot for a later retry. */
    const UCHAR addrs[]={0x1c,0x1c,0x1c,0x1c,0x3c,0x3c};
    const UCHAR regs[]={0,1,2,3,0x3c,0x40};
    for(unsigned i=0;i<6;++i) {
        snapshot();fail_read=true;fail_address=addrs[i];fail_reg=regs[i];
        assert(req(1,RAIL_CLAIM,1,RAIL_ABI)==STATUS_IO_DEVICE_ERROR && !writes && !g_gpuRail.owned);
        fail_read=false;ULONG token=claim();
        fail_write=true;
        if(i!=1) assert(req(0x1c,0,1,63)==STATUS_IO_DEVICE_ERROR && g_gpuRail.owned);
        fail_write=false;
        assert(req(0x1c,0,1,63)==0 && req(0x1c,1,1,63)==0 && req(0x1c,0,1,0xbf)==0);
        fail_write=true;
        assert(req(0x1c,RAIL_RELEASE,1,token<<16)==STATUS_IO_DEVICE_ERROR && g_gpuRail.owned);
        fail_write=false;
        assert(req(0x1c,RAIL_RELEASE,1,token<<16)==0);restored();
    }
    assert(req(0,0x103,0,0)==STATUS_NOT_SUPPORTED); /* Never invent memory rate. */
    sensor=-1;assert(req(0,0x102,0,0)==STATUS_IO_DEVICE_ERROR);
    puts("PASS: production Icosa identity, token ownership, MAX77621/GPIO6 prepare/restore, partial failures and restart (host model)");
}
'''
with tempfile.TemporaryDirectory() as temp:
    out=Path(temp); c=out/'test.c'
    c.write_text(shim+'\n#include "erista_gpu.h"\n'+request+tests)
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(root),str(c),'-o',str(out/'test')],check=True)
    subprocess.run([str(out/'test')],check=True)
