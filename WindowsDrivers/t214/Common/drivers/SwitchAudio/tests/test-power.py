#!/usr/bin/env python3
"""Run the production B01 PortCls ownership and D-state implementation.

Hardware and PortCls are explicit host substitutes; not an audio playback test.
"""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[4]/'Hoag/drivers/SwitchAudio/src'
shim=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <new>
#include <cstring>
using LONG=int32_t;using ULONG=uint32_t;using BOOLEAN=bool;using NTSTATUS=int32_t;
using VOID=void;using PVOID=void*;using REFIID=unsigned;using KIRQL=unsigned;using PDEVICE_OBJECT=void*;
using PDEVICE_CAPABILITIES=void*;
enum DEVICE_POWER_STATE {PowerDeviceUnspecified,PowerDeviceD0,PowerDeviceD1,PowerDeviceD2,PowerDeviceD3};
struct POWER_STATE {DEVICE_POWER_STATE DeviceState;};
#define STDMETHODIMP_(t) t
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#define UNREFERENCED_PARAMETER(a) (void)(a)
#define PAGED_CODE()
#define SA_NEW new(std::nothrow)
#define TRUE true
#define FALSE false
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_INVALID_PARAMETER (-1)
#define STATUS_DEVICE_NOT_READY (-2)
#define STATUS_INVALID_DEVICE_STATE (-3)
#define STATUS_INSUFFICIENT_RESOURCES (-4)
#define IID_IUnknown 0
#define IID_IAdapterPowerManagement 1
#define IsEqualGUIDAligned(a,b) ((a)==(b))
#define RT5640_SPK_VOL 1
#define RT5640_HP_VOL 2
#define SA_SPK_VOL 0x0808
#define SA_HP_VOL 0x1818
#define SA_MUTE 0x8080
#define I2S1_RX_ENABLE 0x1000
#define I2S1_ENABLE 0x1080
#define ADMA_LENGTH 0x1000
#define AHUB_LENGTH 0x2000
struct IAdapterPowerManagement {virtual NTSTATUS QueryInterface(REFIID,PVOID*)=0;virtual ULONG AddRef()=0;virtual ULONG Release()=0;
 virtual NTSTATUS QueryPowerChangeState(POWER_STATE)=0;virtual NTSTATUS QueryDeviceCapabilities(PDEVICE_CAPABILITIES)=0;virtual void PowerChangeState(POWER_STATE)=0;};
struct Resources {unsigned refs=1;void AddRef(){++refs;}void Release(){assert(refs>1);--refs;}};
using PRESOURCELIST=Resources*;
static struct {unsigned Lock{};bool Ready{true};void *Ahub{(void*)1},*Adma{(void*)2},*Spb{(void*)3},*Gpio{(void*)4},*JackThread{(void*)5};unsigned PowerEpoch{};} g_Hw;
static unsigned ape=15,reads,writes,muted,paused,stopped,starts,unmaps,dma_stops;
static bool fail_register,fail_jack,fail_retire,control_held;
static unsigned held_releases,lifetime_ends;
class SaControlGuard { public: SaControlGuard(){assert(!control_held);control_held=true;}~SaControlGuard(){control_held=false;} };
static uint32_t regs[0x2000/4];static IAdapterPowerManagement *pc;
static LONG InterlockedIncrement(LONG *v){return ++*v;}static LONG InterlockedDecrement(LONG *v){return --*v;}
static void KeAcquireSpinLock(unsigned *l,KIRQL *v){assert(!*l);*l=1;*v=0;}
static void KeReleaseSpinLock(unsigned *l,KIRQL v){assert(*l==1&&!v);*l=0;}
static unsigned SaCheckApe(){assert(!g_Hw.Lock);return ape;}
static unsigned RdAhub(unsigned a){assert(g_Hw.Ahub&&ape==15&&a<0x2000);++reads;return regs[a/4];}
static void WrAhub(unsigned a,unsigned v){assert(g_Hw.Ahub&&ape==15&&a<0x2000);++writes;regs[a/4]=v;}
static NTSTATUS SaAdmaStop(){assert(control_held&&!g_Hw.Lock);++dma_stops;return fail_retire?-9:0;}
static void SaReleaseHeld(){assert(control_held);++held_releases;}
static void SaEndLifetime(){++lifetime_ends;}
static void SaJackPause(){assert(!g_Hw.Lock);g_Hw.JackThread=nullptr;++paused;}
static NTSTATUS SaCodecWrite(unsigned reg,unsigned v){assert(g_Hw.Spb&&(reg==1||reg==2)&&(v&SA_MUTE)==SA_MUTE);++muted;return 0;}
static void SaJackStop(){assert(!g_Hw.Lock);g_Hw.Spb=g_Hw.Gpio=g_Hw.JackThread=nullptr;++stopped;}
static void SaJackStart(PRESOURCELIST r){assert(r&&r->refs==2&&!g_Hw.Lock);++starts;if(!fail_jack){g_Hw.Spb=(void*)3;g_Hw.Gpio=(void*)4;g_Hw.JackThread=(void*)5;}}
static void SaTrace(const wchar_t*,ULONG){}
static void MmUnmapIoSpace(void *p,unsigned size){assert(p&&(size==ADMA_LENGTH||size==AHUB_LENGTH));++unmaps;}
static NTSTATUS PcRegisterAdapterPowerManagement(IAdapterPowerManagement *p,void*){assert(!pc);if(fail_register)return -8;void *q=nullptr;assert(!p->QueryInterface(1,&q));pc=static_cast<IAdapterPowerManagement*>(q);return 0;}
static NTSTATUS PcUnregisterAdapterPowerManagement(void*){assert(pc);pc->Release();pc=nullptr;return 0;}
static void reset(){assert(!pc&&!control_held);g_Hw={};ape=15;reads=writes=muted=paused=stopped=starts=unmaps=dma_stops=held_releases=lifetime_ends=0;fail_register=fail_jack=fail_retire=false;for(unsigned i=0;i<0x800;++i)regs[i]=i^0x112233;}
'''
tests=r'''
int main(){
 Resources r;
 reset();g_Hw.Spb=nullptr;assert(SaB01PowerAttach(nullptr,&r)==STATUS_DEVICE_NOT_READY&&r.refs==1);
 reset();fail_register=true;assert(SaB01PowerAttach(nullptr,&r)<0&&r.refs==1&&!pc&&!g_B01Power);
 reset();assert(!SaB01PowerAttach(nullptr,&r)&&r.refs==2);
 assert(SaB01PowerAttach(nullptr,&r)==STATUS_INVALID_DEVICE_STATE);
 assert(pc->QueryPowerChangeState({PowerDeviceUnspecified})<0);
 pc->PowerChangeState({PowerDeviceD3});assert(!g_Hw.Ready&&!g_Hw.JackThread&&muted==2&&reads==15&&!writes);
 unsigned old_stopped=stopped;pc->PowerChangeState({PowerDeviceD3});assert(stopped==old_stopped);
 memset(regs,0,sizeof regs);pc->PowerChangeState({PowerDeviceD0});
 assert(g_Hw.Ready&&g_Hw.PowerEpoch==1&&writes==17&&dma_stops==2&&starts==1&&regs[0x840/4]==((0x840/4)^0x112233));
 pc->PowerChangeState({PowerDeviceD3});ape=0;writes=0;pc->PowerChangeState({PowerDeviceD0});assert(!g_Hw.Ready&&!writes);
 ape=15;pc->PowerChangeState({PowerDeviceD0});assert(g_Hw.Ready&&writes==17);
 SaB01PowerDetach(nullptr);assert(!g_B01Power&&!pc&&r.refs==1);
 reset();assert(!SaB01PowerAttach(nullptr,&r));pc->PowerChangeState({PowerDeviceD3});fail_jack=true;pc->PowerChangeState({PowerDeviceD0});assert(!g_Hw.Ready);fail_jack=false;pc->PowerChangeState({PowerDeviceD0});assert(g_Hw.Ready);SaB01PowerDetach(nullptr);assert(r.refs==1);
 reset();assert(!SaB01PowerAttach(nullptr,&r));pc->PowerChangeState({PowerDeviceD3});fail_retire=true;
 pc->PowerChangeState({PowerDeviceD0});assert(!g_Hw.Ready);fail_retire=false;
 pc->PowerChangeState({PowerDeviceD0});assert(g_Hw.Ready);SaB01PowerDetach(nullptr);assert(r.refs==1);
 reset();assert(SaB01StartResult(-5)==-5&&!g_Hw.Ready&&!g_Hw.Ahub&&!g_Hw.Adma&&unmaps==2);
 reset();fail_retire=true;assert(SaB01StartResult(-5)==-5&&!g_Hw.Ready&&g_Hw.Ahub&&g_Hw.Adma&&!unmaps&&!held_releases&&!lifetime_ends);
 puts("PASS: B01 PortCls references, D3 gate/mute/join, D0 register restore and DMA epoch, unavailable clock/jack rejection, failed-start mapping cleanup");
}
'''
with tempfile.TemporaryDirectory(prefix='b01-audio-power-') as tmp:
    out=Path(tmp)
    (out/'test.cpp').write_text(shim+(root/'b01_power.h').read_text()+tests)
    subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(out/'test.cpp'),'-o',str(out/'test')],check=True)
    subprocess.run([str(out/'test')],check=True)
