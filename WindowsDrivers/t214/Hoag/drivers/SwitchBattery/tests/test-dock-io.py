#!/usr/bin/env python3
"""Production dock/SPB integration with explicit WDF/clock/register substitutes."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]/'src'
code=r'''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <wchar.h>
#include <stdio.h>
#include <pthread.h>
#include "usb_pd.h"
#include "bm92_dock.h"
#include "dock_ioctl.h"
typedef int32_t NTSTATUS,LONG;typedef uint32_t ULONG;typedef uint16_t USHORT;
typedef uint8_t UCHAR,BOOLEAN;typedef uint64_t ULONGLONG;typedef void VOID;
typedef struct device {
 unsigned PdBoard,Connections,Usbc;void *Pd,*Charger,*PdInterrupt;
 LONG PdAlerts;SWDOCK_STATE Dock;ULONGLONG DockCurrentDue,DockTime;
 BOOLEAN DockFault,DockConnected,Stopping,PdConfigured;
 NTSTATUS DockStatus,DockLastError;USHORT DockAlerts;
} DEVICE,*PSWBAT_DEVICE;
#define SWITCH_B01_BATTERY 1
#define TRUE 1
#define FALSE 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_NOT_SUPPORTED -100
#define STATUS_DEVICE_PROTOCOL_ERROR -101
#define STATUS_IO_TIMEOUT -102
#define STATUS_DEVICE_BUSY -103
#define STATUS_DEVICE_NOT_READY -104
#define MAXULONG UINT32_MAX
#define BM_STATUS1 3
#define BM_SRC_MODE 0x1000
#define BM_INSERT 0x80
#define BM_CMD_BUSY 0x2000
#define BQ_INPUT_SRC 0
#define BQ_IINLIM_MASK 7
#define UsbcIdle 0
#define UsbcSink 2
#define RtlZeroMemory(p,n) memset(p,0,n)
static DEVICE dev;static uint8_t regs[256][29],input;
static pthread_mutex_t irq=PTHREAD_MUTEX_INITIALIZER;
static unsigned lock_depth,ops,sleeps,configures,writes,ack_stop,fail_once,fail_reg,keep_busy;
static uint64_t clock100ns=100000;
static uint64_t KeQueryInterruptTime(void){return clock100ns;}
static void WdfInterruptAcquireLock(void *p){assert(p==&irq);pthread_mutex_lock(&irq);assert(!lock_depth);lock_depth=1;}
static void WdfInterruptReleaseLock(void *p){assert(p==&irq&&lock_depth==1);lock_depth=0;pthread_mutex_unlock(&irq);}
static LONG InterlockedExchange(LONG *p,LONG n){LONG old=*p;*p=n;return old;}
static NTSTATUS SwBatReadRegs(void *t,UCHAR r,UCHAR *out,ULONG n){
 ++ops;if(fail_once&&r==fail_reg){fail_once=0;return -200;}
 if(t==dev.Charger){assert(n==1);*out=input;return 0;}
 assert(t==dev.Pd&&lock_depth==1&&n<=29);memcpy(out,regs[r],n);if(r==2)memset(regs[2],0,2);return 0;
}
static NTSTATUS SwBatRead16(void *t,UCHAR r,USHORT *v){UCHAR b[2];NTSTATUS s=SwBatReadRegs(t,r,b,2);if(!s)*v=(USHORT)(b[0]|((USHORT)b[1]<<8));return s;}
static NTSTATUS SwBatWriteRegs(void *t,UCHAR r,const UCHAR *v,ULONG n){
 assert(t==dev.Pd&&lock_depth==1&&n<=29);++writes;memcpy(regs[r],v,n);
 if(r==5&&v[0]==0x3b&&ack_stop){regs[2][0]|=4;regs[0x18][1]=0;}
 if(r==5&&v[0]==1&&!keep_busy){regs[3][1]&=~0x20;regs[2][0]|=4;}
 return 0;
}
static NTSTATUS SwBatWrite8(void *t,UCHAR r,UCHAR v){assert(t==dev.Charger&&r==0);input=v;return 0;}
static NTSTATUS SwBatConfigureSink(PSWBAT_DEVICE d){assert(d==&dev&&!lock_depth);++configures;return 0;}
static void SwBatTrace(const wchar_t *n,ULONG v){(void)n;(void)v;}
static void SwBatSleepMs(ULONG n){assert(n==20&&!lock_depth);clock100ns+=(ULONGLONG)n*10000;++sleeps;}
#include "dock_io.h"
static void reset(unsigned b){
 memset(&dev,0,sizeof(dev));memset(regs,0,sizeof(regs));ops=sleeps=configures=writes=fail_once=keep_busy=0;ack_stop=1;
 dev.PdBoard=b;dev.Connections=3;dev.Pd=&regs;dev.Charger=&input;dev.PdInterrupt=&irq;dev.PdConfigured=1;
 dev.Usbc=1;regs[3][0]=0x80;regs[3][1]=0x12;input=7;clock100ns=100000;
}
int main(void){
 SWBAT_DOCK_STATUS snapshot;
 reset(SwBatLite);SwBatDockPoll(&dev);assert(!ops);assert(SwBatDockStop(&dev)==0);
 reset(SwBatIowa);dev.Usbc=UsbcIdle;SwBatDockPoll(&dev);assert(!ops);dev.Usbc=1;
 SwBatDockPoll(&dev);assert(dev.Dock.phase==SwDockVdm&&dev.Dock.owned);
 regs[2][1]=8;fail_once=1;fail_reg=3;SwBatDockPoll(&dev);assert(dev.Dock.phase==SwDockVdm&&dev.DockAlerts==0x800);
 SwBatDockPoll(&dev);assert(dev.Dock.phase==SwDockAccept&&!dev.DockAlerts&&regs[5][0]==0x16);
 reset(SwBatAula);dev.Dock=(SWDOCK_STATE){.phase=SwDockReady,.owned=1,.dp_owned=1,.configured=1,.lanes=4,.max_lanes=4,.epoch=8};
 regs[0x18][0]=0x82;regs[0x18][1]=0x80;SwBatDockPoll(&dev);SwBatDockSnapshot(&dev,&snapshot);
 assert(snapshot.Flags==(SWBAT_DOCK_VALID|SWBAT_DOCK_CONFIGURED|SWBAT_DOCK_OWNER_RETAINED)&&snapshot.Lanes==4&&snapshot.DpStatus==0x8082);
 unsigned old_ops=ops;SwBatDockSnapshot(&dev,&snapshot);assert(ops==old_ops);clock100ns+=20010000;SwBatDockSnapshot(&dev,&snapshot);assert(!(snapshot.Flags&SWBAT_DOCK_VALID));
 dev.Stopping=1;assert(SwBatDockStop(&dev)==0&&!dev.Dock.owned&&!dev.DockTime&&sleeps==1);SwBatDockSnapshot(&dev,&snapshot);assert(!snapshot.Flags);
 reset(SwBatIowa);dev.Dock=(SWDOCK_STATE){.phase=SwDockVdm,.owned=1,.dp_owned=1};regs[3][1]|=0x20;keep_busy=1;
 assert(SwBatDockStop(&dev)==STATUS_IO_TIMEOUT&&dev.Dock.owned&&sleeps==100);
 keep_busy=0;assert(SwBatDockStop(&dev)==0&&!dev.Dock.owned); /* fresh retry reconciles */
 reset(SwBatAula);dev.Dock=(SWDOCK_STATE){.phase=SwDockReady,.owned=1,.dp_owned=1,.configured=1};dev.Usbc=UsbcSink;dev.DockCurrentDue=clock100ns/10000+2000;
 SwBatDockPoll(&dev);assert(!configures);clock100ns+=20000000;SwBatDockPoll(&dev);assert(configures==1&&!dev.DockCurrentDue);
 reset(SwBatIowa);dev.Dock.phase=SwDockVdm;dev.Dock.owned=1;dev.Dock.deadline=6000;dev.PdAlerts=0x800;
 SwBatDockPoll(&dev);assert(!dev.PdAlerts&&dev.Dock.phase==SwDockAccept);
 puts("Dock/SPB owner: serialized alerts+commands, transient read preservation, cached status, stale/Dx invalidation, bounded stop and retained-owner retry PASS (model)");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.c').write_text(code)
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-pthread','-I'+str(root),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
