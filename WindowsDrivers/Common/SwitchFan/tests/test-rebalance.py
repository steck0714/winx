#!/usr/bin/env python3
"""Execute production Icosa/B01 release/restart against resource-hub/PNP models."""
from pathlib import Path
import re,subprocess,tempfile
wd=Path(__file__).resolve().parents[3]
def function(text,name):
 m=re.search(r'^(?:static )?NTSTATUS '+name+r'\(',text,re.M);assert m,name
 a=text.index('{',m.start());b=a+1;n=1
 while n:n+=(text[b]=='{')-(text[b]=='}');b+=1
 return text[m.start():b]+'\n'
prelude=r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <wchar.h>
typedef uint32_t ULONG;typedef int32_t NTSTATUS;typedef uint8_t UCHAR;typedef void VOID,*PVOID,*WDFIOTARGET,*WDFCMRESLIST;
typedef struct {uint64_t QuadPart;} LARGE_INTEGER;
typedef struct {unsigned n;} SW_THERMAL_POLICY;
typedef struct device {
 void *Sensor,*GpuPmic,*SystemPmic,*Pmic,*Timer,*BacklightLock,*DisplayCallback,*Car;
 volatile UCHAR *Pwm,*BacklightPwm;ULONG PwmLength,BacklightLength,BacklightReady,DisplayState,Brightness;
 LARGE_INTEGER SensorId,GpuPmicId,SystemPmicId,PmicIds[2];
 unsigned ConnectionCount,Stopping,Failures;SW_THERMAL_POLICY Thermal;
 struct {unsigned PmicAddress;}Config;
} DEV,*PSWFAN_DEVICE,*WDFDEVICE;
#define TRUE 1
#define FALSE 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_NOT_READY -1
#define STATUS_DEVICE_BUSY -2
#define STATUS_UNSUCCESSFUL -3
#define FAILSAFE_DUTY 236
#define RTL_NUMBER_OF(a) (sizeof(a)/sizeof((a)[0]))
#define WDF_REL_TIMEOUT_IN_MS(n) (n)
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define SwFanGetDevice(d) (d)
static DEV dev;static PSWFAN_DEVICE g_B01Device,g_EristaDevice;
static unsigned locked,mapped,unmaps,closes,deletes,opens,starts,stops,registrations,unregistrations,owned_busy,gpu_releases;
static uint64_t failed_id,opened[8];static int SwFanDisplayStateGuid;
static void WdfWaitLockAcquire(void *p,void *d){assert(p==dev.BacklightLock&&!d&&!locked);locked=1;}
static void WdfWaitLockRelease(void *p){assert(p==dev.BacklightLock&&locked);locked=0;}
static NTSTATUS SwDpReleaseOwned(void){return owned_busy?STATUS_DEVICE_BUSY:0;}
static NTSTATUS SwGpuReleaseOwned(void){++gpu_releases;return 0;}
static void WdfTimerStop(void *t,int wait){assert(t==dev.Timer&&wait&&!locked);++stops;}
static void WdfTimerStart(void *t,unsigned delay){assert(t==dev.Timer&&delay==500);++starts;}
static void SwFanSetDuty(PSWFAN_DEVICE d,unsigned duty){assert(d==&dev&&mapped&&(duty==76||duty==236));}
static NTSTATUS SwCpuApply(PSWFAN_DEVICE d,int apply){assert(d==&dev&&!apply);return 0;}
static NTSTATUS SwFanApplyBacklight(PSWFAN_DEVICE d){assert(d==&dev&&mapped&&locked&&d->Brightness==42);return 0;}
static void MmUnmapIoSpace(void *p,ULONG n){assert(p==(void*)dev.Pwm&&n==4&&mapped&&!dev.DisplayCallback);mapped=0;++unmaps;}
static void WdfIoTargetClose(void *p){assert(p);++closes;}
static void WdfObjectDelete(void *p){assert(p);++deletes;}
static NTSTATUS SwFanOpenTarget(WDFDEVICE d,LARGE_INTEGER id,void **p){assert(d==&dev&&!*p);if(id.QuadPart==failed_id)return STATUS_UNSUCCESSFUL;assert(opens<8);opened[opens++]=id.QuadPart;*p=(void*)(uintptr_t)id.QuadPart;return 0;}
static NTSTATUS SwFanConfigureSensor(void *s){assert(s==dev.Sensor&&s);return 0;}
static void SwFanStartBacklight(WDFDEVICE d){assert(d==&dev&&mapped);}
static void SwFanTrace(const wchar_t *n,ULONG v){(void)n;(void)v;}
static void SwFanDisplayStateCallback(void){assert(mapped&&!locked);WdfWaitLockAcquire(dev.BacklightLock,0);assert(SwFanApplyBacklight(&dev)==0);WdfWaitLockRelease(dev.BacklightLock);}
static void *WdfDeviceWdmGetDeviceObject(WDFDEVICE d){return d;}
static NTSTATUS PoRegisterPowerSettingCallback(void *d,int *guid,void(*fn)(void),void *ctx,void **handle){assert(d==&dev&&ctx==&dev&&guid==&SwFanDisplayStateGuid&&!locked&&!*handle);fn();*handle=(void*)9;++registrations;return 0;}
static NTSTATUS PoUnregisterPowerSettingCallback(void *h){assert(h==dev.DisplayCallback&&h&&!locked);SwFanDisplayStateCallback();++unregistrations;return 0;}
'''
tests=r'''
static void init(void){
 memset(&dev,0,sizeof(dev));locked=unmaps=closes=deletes=opens=starts=stops=registrations=unregistrations=owned_busy=gpu_releases=0;failed_id=0;mapped=1;
 dev.BacklightLock=(void*)7;dev.Pwm=(UCHAR*)0x1000;dev.PwmLength=4;dev.Timer=(void*)8;dev.Sensor=(void*)101;dev.SensorId.QuadPart=101;dev.Brightness=42;
#ifdef SWITCH_B01_GPU
 dev.ConnectionCount=4;dev.Pmic=(void*)102;dev.SystemPmic=(void*)104;dev.PmicIds[0].QuadPart=102;dev.PmicIds[1].QuadPart=103;dev.SystemPmicId.QuadPart=104;dev.Config.PmicAddress=0x31;
#else
 dev.ConnectionCount=3;dev.GpuPmic=(void*)102;dev.SystemPmic=(void*)103;dev.GpuPmicId.QuadPart=102;dev.SystemPmicId.QuadPart=103;dev.DisplayCallback=(void*)9;
#endif
}
static void prepare_again(void){
 mapped=1;dev.Pwm=(UCHAR*)0x2000;dev.SensorId.QuadPart=501;dev.GpuPmicId.QuadPart=502;dev.SystemPmicId.QuadPart=503;dev.PmicIds[0].QuadPart=502;dev.PmicIds[1].QuadPart=503;
#ifdef SWITCH_B01_GPU
 dev.Config.PmicAddress=0x33;dev.SystemPmicId.QuadPart=504;
#endif
}
int main(void){
 init();assert(SwFanEvtSuspend(&dev)==0&&dev.Stopping&&!deletes);assert(SwFanEvtRestart(&dev)==0&&!dev.Stopping&&!opens);
 init();owned_busy=1;assert(SwFanEvtReleaseHardware(&dev,0)==STATUS_DEVICE_BUSY&&!dev.Stopping&&!deletes&&!unmaps&&!gpu_releases);
 owned_busy=0;assert(SwFanEvtReleaseHardware(&dev,0)==0&&dev.Stopping&&deletes==3&&unmaps==1&&!dev.Sensor&&!dev.SystemPmic);
 prepare_again();assert(SwFanEvtRestart(&dev)==0&&!dev.Stopping&&opens==3&&opened[0]==501);
#ifdef SWITCH_B01_GPU
 assert(opened[1]==503&&opened[2]==504&&dev.Pmic==(void*)503&&dev.SystemPmic==(void*)504);
#else
 assert(opened[1]==502&&opened[2]==503&&dev.GpuPmic==(void*)502&&dev.SystemPmic==(void*)503&&registrations==1&&unregistrations==1);
#endif
 assert(dev.Brightness==42);assert(SwFanEvtReleaseHardware(&dev,0)==0);prepare_again();failed_id=501;assert(SwFanEvtRestart(&dev)==STATUS_UNSUCCESSFUL&&dev.Stopping&&!dev.Sensor);
 failed_id=0;assert(SwFanEvtRestart(&dev)==0&&!dev.Stopping);assert(SwFanEvtReleaseHardware(&dev,0)==0);
 puts("SwitchFan actual release/restart: retained owner, resource-hub handle renewal, changed PMIC connection, sensor failure and callback drain PASS (model)");return 0;
}
'''
for name,rel in [('icosa','t210/Icosa'),('b01','t214/Hoag')]:
 text=(wd/rel/'drivers/SwitchFan/src/switchfan.c').read_text();extra=''
 if name=='b01':extra=function((wd/rel/'drivers/SwitchFan/src/t214/b01_gpu.h').read_text(),'SwB01Release')
 funcs=''.join(function(text,n)for n in ['SwFanEvtSuspend','SwFanEvtReleaseHardware','SwFanEvtRestart'])
 with tempfile.TemporaryDirectory()as d:
  p=Path(d);(p/'test.c').write_text(('#define SWITCH_B01_GPU 1\n'if name=='b01'else'')+prelude+extra+funcs+tests)
  subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
  subprocess.run([str(p/'test')],check=True)
