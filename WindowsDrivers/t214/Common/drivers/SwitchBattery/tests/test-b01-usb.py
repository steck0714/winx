#!/usr/bin/env python3
"""Run production B01 USB power/PnP/IRQ helpers with faulting SPB/GPIO/WDF models.
This executes register/ownership behavior, not Windows or physical USB acceptance.
"""
from pathlib import Path
import re, subprocess, tempfile
base=Path(__file__).resolve().parents[4]/'Hoag/drivers/SwitchBattery/src'
source=(base/'switchbattery.c').read_text()
def function(name):
    m=re.search(r'^static (?:NTSTATUS|VOID) '+name+r'\(',source,re.M)
    b=source.index('{',m.start());e=b+1;depth=1
    while depth:
        depth+=(source[e]=='{')-(source[e]=='}');e+=1
    return source[m.start():e]+'\n'
prelude=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <assert.h>
typedef int32_t NTSTATUS,LONG;
typedef uint32_t ULONG,*PULONG;
typedef uint16_t USHORT;
typedef uint8_t UCHAR,BOOLEAN;
typedef void VOID;
typedef size_t ULONG_PTR;
typedef union {struct {ULONG LowPart;LONG HighPart;};uint64_t QuadPart;} LARGE_INTEGER;
typedef struct io {unsigned kind;UCHAR byte[256];USHORT word[256];UCHAR pin;} IO,*WDFIOTARGET;
typedef struct device *WDFDEVICE;
typedef void *WDFINTERRUPT,*WDFWORKITEM,*WDFKEY;
typedef int WDF_POWER_DEVICE_STATE;
typedef struct device {
 WDFIOTARGET Gauge,Charger,Pd,VbusSupply,VconnSupply;
 LARGE_INTEGER VbusId,VconnId,ChargerId,PdId;
 WDFINTERRUPT PdInterrupt;WDFWORKITEM PdIrqWork;
 ULONG Connections,PdBoard,GpioConnections,PdIrqCount;
 volatile LONG PdAlerts,PdIrqFault;volatile BOOLEAN PdIrqMasked,PdD0;
 USHORT PdSavedConfig,PdSavedVendor;
 BOOLEAN PdSaved,PdSuppliesReady,PdSupplyOwned,PdConfigured,Stopping,ChargeInhibited,SuspendChargeDisabled;
 unsigned Usbc;void *Lock;
} DEVICE,*PSWBAT_DEVICE;
typedef struct {void *p;size_t n;} WDF_MEMORY_DESCRIPTOR;
typedef struct {int Timeout;} WDF_REQUEST_SEND_OPTIONS;
typedef struct {unsigned Type;struct {struct {unsigned Class,Type,IdLowPart,IdHighPart;} Connection;} u;} RESOURCE,*PCM_PARTIAL_RESOURCE_DESCRIPTOR;
typedef struct {unsigned Count;RESOURCE Item[10];} RESLIST,*WDFCMRESLIST;
typedef struct {BOOLEAN(*Isr)(WDFINTERRUPT,ULONG);NTSTATUS(*EvtInterruptEnable)(WDFINTERRUPT,WDFDEVICE),(*EvtInterruptDisable)(WDFINTERRUPT,WDFDEVICE);BOOLEAN PassiveHandling,AutomaticSerialization,CanWakeDevice;PCM_PARTIAL_RESOURCE_DESCRIPTOR InterruptRaw,InterruptTranslated;} WDF_INTERRUPT_CONFIG;
typedef struct {VOID(*Callback)(WDFWORKITEM);BOOLEAN AutomaticSerialization;} WDF_WORKITEM_CONFIG;
typedef struct {WDFDEVICE ParentObject;} WDF_OBJECT_ATTRIBUTES;
#define SWITCH_B01_BATTERY 1
#define TRUE 1
#define FALSE 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_NOT_READY -1
#define STATUS_DEVICE_PROTOCOL_ERROR -2
#define STATUS_DEVICE_CONFIGURATION_ERROR -3
#define STATUS_NOT_SUPPORTED -4
#define STATUS_DEVICE_BUSY -5
#define STATUS_DEVICE_HARDWARE_ERROR -6
#define STATUS_DEVICE_DATA_ERROR -7
#define IO_ERROR -8
#define CmResourceTypeConnection 1
#define CmResourceTypeInterrupt 2
#define CM_RESOURCE_CONNECTION_CLASS_GPIO 3
#define CM_RESOURCE_CONNECTION_TYPE_GPIO_IO 4
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define RTL_NUMBER_OF(a) (sizeof(a)/sizeof((a)[0]))
#define WDF_NO_OBJECT_ATTRIBUTES NULL
#define WDF_REQUEST_SEND_OPTION_TIMEOUT 1
#define WDF_REL_TIMEOUT_IN_MS(x) (x)
#define WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(m,b,s) (*(m)=(WDF_MEMORY_DESCRIPTOR){(b),(s)})
#define WDF_REQUEST_SEND_OPTIONS_INIT(o,f) ((o)->Timeout=0)
#define WDF_INTERRUPT_CONFIG_INIT(c,i,d) (*(c)=(WDF_INTERRUPT_CONFIG){.Isr=(i)})
#define WDF_WORKITEM_CONFIG_INIT(c,f) (*(c)=(WDF_WORKITEM_CONFIG){.Callback=(f)})
#define WDF_OBJECT_ATTRIBUTES_INIT(a) memset((a),0,sizeof(*(a)))
#define IOCTL_GPIO_WRITE_PINS 0x8001
#define PLUGPLAY_REGKEY_DRIVER 1
#define KEY_QUERY_VALUE 1
#define DECLARE_CONST_UNICODE_STRING(n,v) const wchar_t *n=(v)
#define BQ_PWR_ON 1
#define BQ_MODE_CHARGE 0x10
#define BQ_MODE_OTG 0x20
#define BQ_MODE_MASK 0x30
#define BQ_RESET_BITS 0xc0
#define CHARGER_SYSSTAT 8
#define BQ_VENDOR_PART 10
#define BM_STATUS1 3
#define BM_STATUS2 4
#define BM_CONFIG1 6
#define BM_VENDOR_CONFIG 0x1a
#define BM_FW_TYPE 0x4b
#define BM_FW_REV 0x4c
#define BM_INSERT (1<<7)
#define BM_SRC_MODE (1<<12)
#define BM_OTG_INSERT (1<<13)
#define BM_VSAFE (1<<10)
#define UsbcIdle 0
#define UsbcHost 1
static DEVICE dev;
static IO pd,charger,vbus,vconn;
static unsigned operations,fail_at,fail_always,fail_after,queued,masked,enables,deletes,closes,lock_depth,ramps;
static WDF_INTERRUPT_CONFIG irq_config;
static WDF_WORKITEM_CONFIG work_config;
static unsigned event_count;static unsigned events[256];
static void event(unsigned e){assert(event_count<256);events[event_count++]=e;}
static int fail(void){++operations;return fail_always||operations==fail_at;}
static PSWBAT_DEVICE SwBatGetDevice(WDFDEVICE d){return d;}
static WDFDEVICE WdfInterruptGetDevice(WDFINTERRUPT i){assert(i==&irq_config);return &dev;}
static void *WdfWorkItemGetParentObject(WDFWORKITEM w){assert(w==&work_config);return &dev;}
static void SwBatTrace(const wchar_t *s,ULONG v){(void)s;(void)v;}
static void SwBatSleepMs(ULONG ms){assert(ms==10);++ramps;event(10);}
static LONG InterlockedExchange(volatile LONG *p,LONG v){LONG old=*p;*p=v;return old;}
static LONG InterlockedOr(volatile LONG *p,LONG v){LONG old=*p;*p|=v;return old;}
static void WdfWaitLockAcquire(void *l,void *t){(void)l;(void)t;assert(lock_depth++==0);}
static void WdfWaitLockRelease(void *l){(void)l;assert(--lock_depth==0);}
static NTSTATUS SwBatReadRegs(WDFIOTARGET t,UCHAR r,UCHAR *v,ULONG n){assert(t&&n==1);if(fail())return IO_ERROR;*v=t->byte[r];return 0;}
static NTSTATUS SwBatRead16(WDFIOTARGET t,UCHAR r,USHORT *v){assert(t==&pd);if(fail())return IO_ERROR;*v=t->word[r];if(r==2)t->word[r]=0;return 0;}
static NTSTATUS SwBatWrite8(WDFIOTARGET t,UCHAR r,UCHAR v){assert(t==&charger);int f=fail();if(!f||fail_after)t->byte[r]=v;event(0x10000|(r<<8)|v);return f?IO_ERROR:0;}
static NTSTATUS SwBatWriteRegs(WDFIOTARGET t,UCHAR r,const UCHAR *v,ULONG n){assert(t==&pd&&n==2);int f=fail();if(!f||fail_after)t->word[r]=(USHORT)(v[0]|(v[1]<<8));return f?IO_ERROR:0;}
static NTSTATUS WdfIoTargetSendIoctlSynchronously(WDFIOTARGET t,void *q,ULONG ctl,WDF_MEMORY_DESCRIPTOR *in,WDF_MEMORY_DESCRIPTOR *out,WDF_REQUEST_SEND_OPTIONS *opt,ULONG_PTR *bytes){
 (void)q;assert((t==&vbus||t==&vconn)&&ctl==IOCTL_GPIO_WRITE_PINS&&in->n==1&&out->n==1&&opt->Timeout==500);
 int f=fail();UCHAR value=*(UCHAR*)in->p;assert(value<=1);event(t->kind*100+value);
 if(!f||fail_after)t->pin=value;*(UCHAR*)out->p=value;*bytes=1;return f?IO_ERROR:0;
}
static NTSTATUS WdfDeviceOpenRegistryKey(WDFDEVICE d,ULONG k,ULONG a,void *x,WDFKEY *out){(void)k;(void)a;(void)x;*out=d;return 0;}
static NTSTATUS WdfRegistryQueryULong(WDFKEY k,const wchar_t **n,ULONG *v){assert(k==&dev&&!wcscmp(*n,L"PdBoard"));*v=2;return 0;}
static void WdfRegistryClose(WDFKEY k){assert(k==&dev);}
static ULONG WdfCmResourceListGetCount(WDFCMRESLIST l){return l->Count;}
static PCM_PARTIAL_RESOURCE_DESCRIPTOR WdfCmResourceListGetDescriptor(WDFCMRESLIST l,ULONG i){assert(l&&i<l->Count);return &l->Item[i];}
static NTSTATUS WdfInterruptCreate(WDFDEVICE d,WDF_INTERRUPT_CONFIG *c,void *a,WDFINTERRUPT *out){(void)a;assert(d==&dev&&c->CanWakeDevice&&c->PassiveHandling&&!c->AutomaticSerialization&&c->InterruptRaw&&c->InterruptTranslated);irq_config=*c;*out=&irq_config;return 0;}
static NTSTATUS WdfWorkItemCreate(WDF_WORKITEM_CONFIG *c,WDF_OBJECT_ATTRIBUTES *a,WDFWORKITEM *out){assert(a->ParentObject==&dev&&!c->AutomaticSerialization);work_config=*c;*out=&work_config;return 0;}
static void WdfWorkItemEnqueue(WDFWORKITEM w){assert(w==&work_config);++queued;}
static void WdfWorkItemFlush(WDFWORKITEM w){assert(w==&work_config);if(queued){queued=0;work_config.Callback(w);}}
#define WdfDeviceFailedAttemptRestart 1
static void WdfDeviceSetFailed(WDFDEVICE d,ULONG action){assert(d==&dev&&action==1&&!lock_depth);++masked;}
static NTSTATUS SwBatOpenTarget(WDFDEVICE d,LARGE_INTEGER id,WDFIOTARGET *out){assert(d==&dev);if(fail())return IO_ERROR;switch(id.LowPart){case 1:*out=&charger;break;case 2:*out=&pd;break;case 3:*out=&vbus;break;case 4:*out=&vconn;break;default:assert(0);}return 0;}
static void WdfIoTargetClose(WDFIOTARGET t){assert(t);++closes;}
static void WdfObjectDelete(void *o){assert(o);++deletes;}
'''
checks=r'''
static RESLIST resources(unsigned g,unsigned irqs){
 RESLIST l={0};
 for(unsigned i=0;i<g;++i)l.Item[l.Count++]=(RESOURCE){.Type=1,.u.Connection={3,4,i+3,0}};
 for(unsigned i=0;i<irqs;++i)l.Item[l.Count++]=(RESOURCE){.Type=2};
 return l;
}
static void reset(void){
 memset(&dev,0,sizeof(dev));memset(&pd,0,sizeof(pd));memset(&charger,0,sizeof(charger));memset(&vbus,0,sizeof(vbus));memset(&vconn,0,sizeof(vconn));
 operations=fail_at=fail_always=fail_after=queued=masked=enables=deletes=closes=lock_depth=ramps=event_count=0;
 vbus.kind=3;vconn.kind=4;dev.Connections=3;dev.PdBoard=2;dev.ChargerId.LowPart=1;dev.PdId.LowPart=2;
 pd.word[BM_FW_TYPE]=0x0603;pd.word[BM_FW_REV]=0x0650;pd.word[BM_CONFIG1]=0xe123;pd.word[BM_VENDOR_CONFIG]=0x4567;
 pd.word[BM_STATUS1]=BM_INSERT|BM_SRC_MODE;pd.word[BM_STATUS2]=BM_OTG_INSERT;charger.byte[10]=0x2f;charger.byte[1]=0x1a;
 RESLIST l=resources(2,1);assert(SwBatB01PrepareResources(&dev,&l,&l)==0);
}
static void start(void){assert(SwBatB01D0Entry(&dev,0)==0);assert(dev.PdD0&&dev.PdSuppliesReady&&dev.PdSupplyOwned&&dev.PdSaved);dev.Stopping=FALSE;}
int main(void){
 reset();dev.Connections=2;RESLIST l=resources(0,0);assert(SwBatB01PrepareResources(&dev,&l,&l)==0);assert(SwBatB01D0Entry(&dev,0)==0&&operations==0);
 for(unsigned g=0;g<4;++g)for(unsigned n=0;n<3;++n){reset();l=resources(g,n);NTSTATUS s=SwBatB01PrepareResources(&dev,&l,&l);assert((s==0)==(g==2&&n==1));}
 reset();start();assert(vbus.pin==1&&vconn.pin==1&&ramps==1);assert(events[event_count-3]==301&&events[event_count-2]==10&&events[event_count-1]==401);
 assert((pd.word[BM_CONFIG1]&0xc000)==0&&!(pd.word[BM_VENDOR_CONFIG]&4));
 assert(SwBatSetBqMode(&dev,BQ_MODE_OTG)==0);assert(charger.byte[1]==0x2b);
 assert(SwBatB01D0Exit(&dev,3)==0);assert(!vbus.pin&&!vconn.pin&&!dev.PdSupplyOwned&&!dev.PdSaved&&!dev.PdD0);assert(pd.word[BM_CONFIG1]==0xe123&&pd.word[BM_VENDOR_CONFIG]==0x4567);
 assert(SwBatB01D0Entry(&dev,3)==0);dev.Stopping=FALSE;dev.SuspendChargeDisabled=TRUE;assert(SwBatB01D0Exit(&dev,3)==0);assert((charger.byte[1]&0x30)==0);
 assert(SwBatB01Release(&dev,&l)==0);assert(closes==4&&dev.Pd==NULL&&dev.PdInterrupt==NULL);
 reset();charger.byte[1]=0x2b;assert(SwBatB01D0Entry(&dev,0)==STATUS_DEVICE_BUSY);assert(!vbus.pin&&!vconn.pin&&!dev.PdSaved);assert(charger.byte[1]==0x2b);
 reset();start();pd.word[BM_STATUS1]|=BM_VSAFE;unsigned before=event_count;assert(SwBatSetBqMode(&dev,BQ_MODE_OTG)==STATUS_DEVICE_BUSY);assert(event_count==before);
 reset();start();dev.ChargeInhibited=TRUE;assert(SwBatSetBqMode(&dev,BQ_MODE_CHARGE)==0&&!(charger.byte[1]&0x30));
 reset();start();unsigned steps=operations;
 for(unsigned after=0;after<2;++after)for(unsigned n=1;n<=steps;++n){
  reset();fail_at=n;fail_after=after;NTSTATUS s=SwBatB01D0Entry(&dev,0);assert(s<0);
  fail_at=0;assert(SwBatB01StopPd(&dev)==0);assert(!dev.PdSupplyOwned&&!dev.PdSaved&&!vbus.pin&&!vconn.pin);assert(pd.word[BM_CONFIG1]==0xe123&&pd.word[BM_VENDOR_CONFIG]==0x4567);
 }
 reset();start();assert(SwBatSetBqMode(&dev,BQ_MODE_OTG)==0);dev.Usbc=UsbcHost;fail_always=1;assert(SwBatB01StopPd(&dev)<0&&dev.PdSupplyOwned&&vbus.pin&&vconn.pin);assert(SwBatB01Release(&dev,&l)<0);assert(closes==4&&!dev.Charger&&!dev.Pd&&!dev.VbusSupply&&!dev.VconnSupply&&!dev.PdInterrupt);
 fail_always=0;l=resources(2,1);assert(SwBatB01PrepareResources(&dev,&l,&l)==0);assert(SwBatB01D0Entry(&dev,0)==0);assert(SwBatB01D0Exit(&dev,3)==0);assert(SwBatB01Release(&dev,&l)==0);
 reset();start();pd.word[2]=0x8001;assert(SwBatB01PdIsr(dev.PdInterrupt,0));assert(dev.PdAlerts==0x8001&&pd.word[2]==0);
 fail_always=1;assert(SwBatB01PdIsr(dev.PdInterrupt,0)&&dev.PdIrqFault&&queued);WdfWorkItemFlush(dev.PdIrqWork);assert(masked==1);
 unsigned ops=operations;assert(SwBatB01PdIsr(dev.PdInterrupt,0));assert(operations==ops&&!queued);
 fail_always=0;assert(SwBatB01D0Exit(&dev,3)==0);assert(!queued);assert(!SwBatB01PdIsr(dev.PdInterrupt,0));
 assert(SwBatB01D0Entry(&dev,3)==0);dev.Stopping=FALSE;pd.word[2]=4;assert(SwBatB01PdIsr(dev.PdInterrupt,0));assert(!dev.PdIrqFault&&dev.PdAlerts==0x8005);
 printf("B01 production USB: resource matrix, D0/D3/release, partner/hold guards, %u startup fault positions x2, release retry and IRQ recovery PASS\n",steps);
}
'''
with tempfile.TemporaryDirectory(prefix='switch-b01-usb-') as tmp:
 p=Path(tmp)/'test.c';p.write_text(prelude+'\n#include "usb_pd.h"\n'+function('SwBatSetBqMode')+function('SwBatPdClear')+function('SwBatConfigurePd')+'\n#include "b01_usb.h"\n'+checks)
 subprocess.run(['cc','-std=c11','-g','-O1','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(base),str(p),'-o',str(Path(tmp)/'test')],check=True)
 subprocess.run([str(Path(tmp)/'test')],check=True)
