#!/usr/bin/env python3
"""Run the actual B01 SwitchFan protocol against controlled SPB/register I/O."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[4]/'Hoag/drivers/SwitchFan/src/t214'
shim=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef uint8_t UCHAR;
typedef uint32_t ULONG;
typedef uint64_t ULONGLONG;
typedef int64_t LONGLONG;
typedef void *WDFIOTARGET;
typedef uintptr_t ULONG_PTR;
typedef int32_t NTSTATUS;
typedef bool BOOLEAN;
typedef void VOID;
typedef void *PVOID;
typedef struct {int64_t QuadPart;} LARGE_INTEGER,PHYSICAL_ADDRESS;
#define TRUE true
#define FALSE false
#define MAXULONG UINT32_MAX
#define KernelMode 0
#define MmNonCached 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_BUSY (-1)
#define STATUS_INVALID_DEVICE_STATE (-2)
#define STATUS_INVALID_PARAMETER (-3)
#define STATUS_IO_DEVICE_ERROR (-4)
#define STATUS_ACCESS_DENIED (-5)
#define STATUS_DEVICE_NOT_READY (-6)
#define STATUS_NOT_SUPPORTED (-7)
#define STATUS_DEVICE_PROTOCOL_ERROR (-8)
#define STATUS_DEVICE_DATA_ERROR (-9)
#define STATUS_DEVICE_CONFIGURATION_ERROR (-10)
#define WDF_REQUEST_SEND_OPTION_TIMEOUT 1
#define WDF_REL_TIMEOUT_IN_MS(v) (v)
#define TMP451_REMOTE 1
#define TMP451_LOCAL 0
static ULONG hidrev=0x2120,odm4=0x10000,phase,reset=0x1000000,clamp=1,pllp=0x48000000;
static UCHAR regs[256],temperature=42;
static int fail_read=-1,fail_write=-1;
static ULONG writes;
static bool locked,short_write,user_mode,forbid_disable;
typedef struct { void *Pmic,*Sensor,*BacklightLock;bool Stopping,IsLite,CpuConfigured;struct {ULONG PmicAddress;} Config;void *SystemPmic;ULONG DpBoard;} DEV,*PSWFAN_DEVICE,*WDFDEVICE;
typedef struct {void *buffer;size_t bytes;} REQUEST,*WDFREQUEST;
typedef struct {void *buffer;size_t size;} WDF_MEMORY_DESCRIPTOR;
typedef struct {int Timeout;} WDF_REQUEST_SEND_OPTIONS;
#define WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(m,b,n) (*(m)=(WDF_MEMORY_DESCRIPTOR){b,n})
#define WDF_REQUEST_SEND_OPTIONS_INIT(o,f) ((void)(o),(void)(f))
static DEV dev={(void*)1,(void*)2,(void*)3};
static void KeDelayExecutionThread(int mode,BOOLEAN alert,LARGE_INTEGER *t){(void)mode;(void)alert;(void)t;assert(false); /* DP exercised by Common test-dp-rail.c */}

static volatile ULONG *MmMapIoSpace(PHYSICAL_ADDRESS a,ULONG n,int cache) {
 assert(n==4&&!cache);
 switch(a.QuadPart) {case 0x70000804:return &hidrev;case 0x7000f9d8:return &odm4;
 case 0x7000fa40:return &phase;case 0x6000628c:return &reset;case 0x7000e6d4:return &clamp;case 0x600060a0:return &pllp;default:assert(false);return NULL;}
}
static void MmUnmapIoSpace(void *p,ULONG n) {(void)p;assert(n==4);}
static NTSTATUS SwFanReadReg(void *target,UCHAR reg,UCHAR *value) {
 if(reg==fail_read)return STATUS_IO_DEVICE_ERROR;
 if(target==dev.Sensor){assert(reg<2);*value=temperature;}
 else {assert(target==dev.Pmic);*value=regs[reg];}
 return 0;
}
static NTSTATUS WdfIoTargetSendWriteSynchronously(void *target,void *req,WDF_MEMORY_DESCRIPTOR *m,void *offset,WDF_REQUEST_SEND_OPTIONS *o,ULONG_PTR *written) {
 assert(target==dev.Pmic&&!req&&!offset&&m->size==2&&o->Timeout==200);
 UCHAR *b=m->buffer;++writes;
 if(forbid_disable && b[0]==6)assert(b[1]&1u);
 if(b[0]==fail_write)return STATUS_IO_DEVICE_ERROR;
 regs[b[0]]=b[1];*written=short_write?1:2;return 0;
}
static int WdfRequestGetRequestorMode(WDFREQUEST r) {(void)r;return user_mode?1:0;}
static NTSTATUS WdfRequestRetrieveInputBuffer(WDFREQUEST r,size_t n,void **p,void *actual) {
 (void)actual;if(r->bytes<n)return STATUS_INVALID_PARAMETER;*p=r->buffer;return 0;
}
#define WdfRequestRetrieveOutputBuffer WdfRequestRetrieveInputBuffer
static void WdfWaitLockAcquire(void *p,void *due) {assert(p==dev.BacklightLock&&!due&&!locked);locked=true;}
static void WdfWaitLockRelease(void *p) {assert(p==dev.BacklightLock&&locked);locked=false;}
#define SwFanGetDevice(d) (d)
'''
test=r'''
static NTSTATUS request(ULONG a,ULONG r,ULONG w,ULONG v) {
 BRIDGE_REQUEST op={a,r,w,v};REQUEST req={&op,sizeof(op)};ULONG_PTR info=0;
 NTSTATUS st=SwFanGpuPmic(&dev,&req,&info);
 assert(!locked && (st==0?info==sizeof(op):info==0));return st;
}
static ULONG claim(void) {
 BRIDGE_REQUEST op={5,RAIL_CLAIM,1,RAIL_ABI};REQUEST req={&op,sizeof(op)};ULONG_PTR info=0;
 assert(SwFanGpuPmic(&dev,&req,&info)==0 && (op.address&RAIL_ACK));return op.address&0xffff;
}
static void init(void) {
 memset(&g_gpuRail,0,sizeof(g_gpuRail));memset(regs,0,sizeof(regs));
 regs[6]=0x54;regs[0x23]=0x10;writes=0;fail_read=fail_write=-1;short_write=user_mode=false;
 reset=0x1000000;clamp=1;temperature=42;dev.Stopping=false;
}
int main(void) {
 for(unsigned board=0;board<2;++board) for(phase=0;phase<2;++phase) {
  init();odm4=board?0x40000:0x10000;
  assert(SwB01Identify(&dev)==0 && dev.Config.PmicAddress==(phase?0x33:0x31));
  assert(!dev.IsLite&&!dev.CpuConfigured); /* Neither is a GPU prerequisite. */
  ULONG a=dev.Config.PmicAddress;
  assert(request(a,0x23,1,110)==STATUS_ACCESS_DENIED&&!writes);
  ULONG token=claim();assert(!writes && SwB01QueryStop(&dev)==STATUS_DEVICE_BUSY);
  assert(request(a,0x23,1,110)==0 && request(a,6,1,1)==0 && regs[6]==0x55);
  reset=0;clamp=0;ULONG n=writes;
  assert(request(a,RAIL_RELEASE,1,token<<16)==STATUS_DEVICE_BUSY && writes==n);
  reset=0x1000000;clamp=1;regs[6]=0xa5;
  fail_write=0x23;assert(SwB01Release(&dev)==STATUS_IO_DEVICE_ERROR && g_gpuRail.owned);
  fail_write=-1;assert(request(a,RAIL_RELEASE,1,token<<16)==0 && !g_gpuRail.owned);
  assert(regs[6]==0xa4 && regs[0x23]==0x10); /* Preserve current CPU/DDR bits. */
  n=writes;assert(request(a,RAIL_RELEASE,1,token<<16)==0 && writes==n);
  ULONG newer=claim();assert(newer!=token);
  assert(request(a,RAIL_RELEASE,1,token<<16)==STATUS_INVALID_DEVICE_STATE && g_gpuRail.owned);
  assert(request(a,RAIL_RELEASE,1,newer<<16)==0 && SwB01QueryStop(&dev)==0);
 }
 phase=0;odm4=0x20000;assert(SwB01Identify(&dev)==STATUS_NOT_SUPPORTED); /* Actual Lite is separate. */
 odm4=0x10004;assert(SwB01Identify(&dev)==STATUS_NOT_SUPPORTED);
 odm4=0x10000;hidrev=0x2110;assert(SwB01Identify(&dev)==STATUS_NOT_SUPPORTED);hidrev=0x2120;
 for(unsigned fault=0;fault<5;++fault) {
  init();assert(SwB01Identify(&dev)==0);ULONG a=dev.Config.PmicAddress,token=claim();
  if(fault==0)fail_write=0x23;
  if(fault==1)fail_read=0x23;
  if(fault==2)short_write=true;
  if(fault<3)assert(request(a,0x23,1,110)<0 && g_gpuRail.owned);
  else {
   assert(request(a,0x23,1,110)==0);
   if(fault==3)temperature=80;else regs[0x23]=0x10;
   ULONG n=writes;assert(request(a,6,1,1)<0 && writes==n);
  }
  fail_read=fail_write=-1;short_write=false;temperature=42;
  assert(request(a,RAIL_RELEASE,1,token<<16)==0 && regs[6]==0x54 && regs[0x23]==0x10);
 }
 init();regs[6]=0x55;regs[0x23]=125;assert(SwB01Identify(&dev)==0);ULONG token=claim();
 assert(request(0x31,0x23,1,110)==STATUS_ACCESS_DENIED&&!writes); /* Higher inherited active floor. */
 assert(request(0x31,0x23,1,150)==0);forbid_disable=true;
 assert(request(0x31,RAIL_RELEASE,1,token<<16)==0 && regs[0x23]==125 && regs[6]==0x55);
 user_mode=true;assert(request(0,BRIDGE_QUERY_ADDRESS,0,0)==STATUS_ACCESS_DENIED);user_mode=false;
 assert(request(0,0x103,0,0)==STATUS_NOT_SUPPORTED); /* No fabricated EMC rate. */
 puts("PASS: Iowa/Aula, both PMIC phases, shared claim/release, M1-only SPB writes, rollback, inherited floor, temperature and caller admission (host model)");
}
'''
with tempfile.TemporaryDirectory() as temp:
 out=Path(temp);c=out/'test.c';c.write_text(shim+'\n#include "b01_gpu.h"\n'+test)
 subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers','-I'+str(root),str(c),'-o',str(out/'test')],check=True)
 subprocess.run([str(out/'test')],check=True)
