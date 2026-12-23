#!/usr/bin/env python3
"""Execute the production board/resource admission and battery status reader.

WDF registry/resources and the register transport are modeled on the host;
this is not a Windows PnP, charger or physical battery acceptance test.
"""
from pathlib import Path
import re
import subprocess
import tempfile

base = Path(__file__).resolve().parents[4] / "Hoag/drivers/SwitchBattery/src"
source = (base / "switchbattery.c").read_text()

def function(name):
    start = re.search(r"^(?:static )?NTSTATUS " + name + r"\(", source, re.M).start()
    brace = source.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end] + "\n"

harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef int32_t NTSTATUS, LONG;
typedef void VOID;
typedef uint32_t ULONG, *PULONG;
typedef uint64_t ULONGLONG;
typedef uint16_t USHORT, *PUSHORT;
typedef uint8_t UCHAR, BOOLEAN;
typedef void *WDFIOTARGET;
typedef union { struct {ULONG LowPart; LONG HighPart;}; uint64_t QuadPart; } LARGE_INTEGER, PHYSICAL_ADDRESS;
typedef struct { ULONG PowerState, Capacity, Voltage; LONG Rate; } BATTERY_STATUS, *PBATTERY_STATUS;
typedef struct device { void *Gauge, *Charger; LARGE_INTEGER GaugeId,ChargerId,PdId; ULONG Connections,PdBoard,Stopping;
    ULONG ChargeLimit,ChargeInhibited,ChargeLimitInitialized,SuspendChargeDisabled;NTSTATUS LastLimitStatus;
    struct {ULONG Version,Flags,LastStatus;} Telemetry;ULONGLONG TelemetryTime;struct {unsigned Hold;} BoardCharge;
} *PSWBAT_DEVICE, *WDFDEVICE;
typedef struct { unsigned Type; struct { struct {unsigned Class,Type,IdLowPart,IdHighPart;} Connection;} u; } RESOURCE, *PCM_PARTIAL_RESOURCE_DESCRIPTOR;
typedef struct resources {unsigned count;RESOURCE item[4];} *WDFCMRESLIST;
typedef unsigned WDFKEY;
#define SWITCH_B01_BATTERY 1
#define NT_SUCCESS(x) ((x)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xc00000a3)
#define STATUS_DEVICE_CONFIGURATION_ERROR ((NTSTATUS)0xc0000182)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xc000009a)
#define IO_ERROR ((NTSTATUS)0xc0000185)
#define PLUGPLAY_REGKEY_DRIVER 1
#define KEY_QUERY_VALUE 2
#define WDF_NO_OBJECT_ATTRIBUTES NULL
#define DECLARE_CONST_UNICODE_STRING(n,v) const wchar_t *n=v
#define MmNonCached 0
#define READ_REGISTER_ULONG(p) (*(p))
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define CmResourceTypeConnection 1
#define CM_RESOURCE_CONNECTION_CLASS_SERIAL 2
#define CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C 3
#define BATTERY_POWER_ON_LINE 1
#define BATTERY_DISCHARGING 2
#define BATTERY_CHARGING 4
#define BATTERY_UNKNOWN_RATE ((LONG)0x80000000)
#define GAUGE_REPSOC 6
#define GAUGE_VCELL 9
#define CHARGER_SYSSTAT 8
#define SWBAT_CHARGE_LIMIT_HIGH 85u
#define SWBAT_TELEMETRY_VERSION 1u
#define RtlZeroMemory(p,n) memset(p,0,n)
#define FALSE 0
#define TRUE 1
/* Charge-limit and telemetry subsystems have separate production controls. */
static ULONG SwBatReadParam(const wchar_t *name,ULONG value){assert(!wcscmp(name,L"ChargeLimit"));return value;}
static int SwBatChargeLimitValid(ULONG value){return value==85;}
static void SwBatSampleTelemetry(PSWBAT_DEVICE d,USHORT cell){(void)d;(void)cell;}
static NTSTATUS SwBatApplyChargeLimit(PSWBAT_DEVICE d,ULONG soc){assert(d&&soc<=100);return 0;}
static ULONG board, ids[2];
static unsigned open_fail, query_fail, map_fail, maps, unmaps, closed, reads, read_fail;
static USHORT soc=50*256, cell=4000*8*1000/625;
static UCHAR sys;
static PSWBAT_DEVICE SwBatGetDevice(WDFDEVICE d){return d;}
static NTSTATUS WdfDeviceOpenRegistryKey(WDFDEVICE d,unsigned a,unsigned b,void *c,WDFKEY *k){
    (void)d;(void)a;(void)b;(void)c;*k=1;return open_fail?IO_ERROR:0;
}
static NTSTATUS WdfRegistryQueryULong(WDFKEY k,const wchar_t **n,ULONG *out){
    assert(k==1 && !wcscmp(*n,L"PdBoard"));*out=board;return query_fail?IO_ERROR:0;
}
static void WdfRegistryClose(WDFKEY k){assert(k==1);++closed;}
static PULONG MmMapIoSpace(PHYSICAL_ADDRESS a,unsigned size,unsigned mode){
    assert(size==4 && mode==0);++maps;
    assert(a.QuadPart==0x70000804 || a.QuadPart==0x7000f9d8);
    return maps==map_fail?NULL:&ids[a.QuadPart==0x7000f9d8];
}
static void MmUnmapIoSpace(PULONG p,unsigned size){assert((p==ids || p==ids+1) && size==4);++unmaps;}
static unsigned WdfCmResourceListGetCount(WDFCMRESLIST r){return r->count;}
static PCM_PARTIAL_RESOURCE_DESCRIPTOR WdfCmResourceListGetDescriptor(WDFCMRESLIST r,unsigned i){assert(i<r->count);return &r->item[i];}
static void SwBatTrace(const wchar_t *n,ULONG v){(void)n;(void)v;}
/* Full GPIO/IRQ admission and PnP are executed by test-b01-usb.py. */
static NTSTATUS SwBatB01PrepareResources(WDFDEVICE d,WDFCMRESLIST raw,WDFCMRESLIST r){(void)raw;(void)r;return d->Connections==2?0:STATUS_DEVICE_CONFIGURATION_ERROR;}
static NTSTATUS SwBatReadRegs(void *target,UCHAR reg,UCHAR *out,ULONG length){
    if (++reads==read_fail || !target) return IO_ERROR;
    if(length==2){assert(reg==GAUGE_REPSOC || reg==GAUGE_VCELL);USHORT v=reg==GAUGE_REPSOC?soc:cell;out[0]=v;out[1]=v>>8;}
    else {assert(length==1 && reg==CHARGER_SYSSTAT);*out=sys;}
    return 0;
}
static void reset(unsigned b){board=b;ids[0]=0x2121;ids[1]=b==2?0x10000:0x40000;maps=unmaps=closed=open_fail=query_fail=map_fail=reads=read_fail=0;}
'''
checks = r'''
int main(void){
    (void)SwBatCurrentCode; /* PD arithmetic has its own test_usb_pd.c matrix. */
    struct device d={.Gauge=&d,.Charger=&d};
    struct resources resources={.count=2};
    for(unsigned i=0;i<4;++i) resources.item[i]=(RESOURCE){.Type=1,.u.Connection={2,3,100+i,1}};
    for(unsigned b=2;b<=3;++b){
        reset(b);assert(SwBatEvtPrepareHardware(&d,NULL,(WDFCMRESLIST)&resources)==0);
        assert(d.PdBoard==b && d.GaugeId.LowPart==100 && d.ChargerId.LowPart==101);
        assert(maps==2 && unmaps==2 && closed==1);
        ids[1]=0x20000;assert(SwBatSelectBoard(&d,&d)==STATUS_DEVICE_CONFIGURATION_ERROR);
        reset(b);ids[0]=0x2110;assert(SwBatSelectBoard(&d,&d)==STATUS_DEVICE_CONFIGURATION_ERROR);
        for(unsigned n=1;n<=2;++n){reset(b);map_fail=n;assert(SwBatSelectBoard(&d,&d)==STATUS_INSUFFICIENT_RESOURCES);assert(unmaps==n-1 && closed==1);}
        reset(b);open_fail=1;assert(SwBatSelectBoard(&d,&d)==IO_ERROR && !maps && !closed);
        reset(b);query_fail=1;assert(SwBatSelectBoard(&d,&d)==IO_ERROR && !maps && closed==1);
        for(unsigned n=0;n<=4;++n){reset(b);resources.count=n;NTSTATUS s=SwBatEvtPrepareHardware(&d,NULL,(WDFCMRESLIST)&resources);assert((s==0)==(n==2));}
        resources.count=2;
    }
    for(unsigned b=0;b<=1;++b){reset(b);assert(SwBatSelectBoard(&d,&d)==STATUS_DEVICE_CONFIGURATION_ERROR);}
    BATTERY_STATUS out;
    for(unsigned v=0;v<4;++v) for(unsigned c=0;c<4;++c) for(unsigned pg=0;pg<2;++pg){
        reset(2);sys=(v<<6)|(c<<4)|(pg<<2);assert(SwBatReadStatus(&d,&out)==0);
        unsigned online=(v==1 || v==2)&&pg;
        assert(out.PowerState==(online?(1u|((c==1 || c==2)?4u:0u)):2u));
        assert(out.Capacity==50 && out.Voltage==4000 && out.Rate==BATTERY_UNKNOWN_RATE);
    }
    reset(3);soc=150*256;assert(SwBatReadStatus(&d,&out)==0 && out.Capacity==100);
    for(unsigned n=1;n<=2;++n){reset(2);read_fail=n;memset(&out,0x55,sizeof out);BATTERY_STATUS old=out;assert(SwBatReadStatus(&d,&out)==IO_ERROR && !memcmp(&out,&old,sizeof out));}
    reset(3);read_fail=3;sys=0xa4;assert(SwBatReadStatus(&d,&out)==0 && out.PowerState==BATTERY_DISCHARGING);
    puts("B01 battery: real board/INF policy, exact two SPB resources, failure cleanup, battery/AC/OTG readings passed");
}
'''
with tempfile.TemporaryDirectory(prefix="switch-b01-battery-") as tmp:
    root = Path(tmp)
    code = harness + (base / "usb_pd.h").read_text()
    code += "\n".join(function(n) for n in ["SwBatSelectBoard", "SwBatEvtPrepareHardware", "SwBatRead16", "SwBatReadStatus"])
    (root / "test.c").write_text(code + checks)
    subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-g", str(root / "test.c"), "-o", str(root / "test")], check=True)
    subprocess.run([str(root / "test")], check=True)

# The same real selector in the native provider accepts only Icosa/Hoag.
native_checks = r'''
int main(void){
    (void)SwBatReadStatus;(void)SwBatB01PrepareResources;(void)SwBatCurrentCode;
    struct device d={.Gauge=&d,.Charger=&d};struct resources resources={.count=2};
    for(unsigned i=0;i<2;++i)resources.item[i]=(RESOURCE){.Type=1,.u.Connection={2,3,100+i,1}};
    for(unsigned b=0;b<2;++b){
        reset(b);ids[0]=b?0x2121:0x2111;ids[1]=b?0x200f8:0xfc;
        assert(SwBatEvtPrepareHardware(&d,NULL,&resources)==0&&d.PdBoard==b&&maps==unmaps&&closed==1);
        ids[1]=b?0x10000:0xf8;assert(SwBatSelectBoard(&d,&d)==STATUS_DEVICE_CONFIGURATION_ERROR);
    }
    for(unsigned b=2;b<=3;++b){reset(b);assert(SwBatSelectBoard(&d,&d)==STATUS_DEVICE_CONFIGURATION_ERROR&&!maps);}
    puts("Native battery: verified Icosa/Hoag selector and rejected B01 provider IDs passed");
}
'''
with tempfile.TemporaryDirectory(prefix="switch-native-battery-") as tmp:
    root=Path(tmp)
    native=code.replace("#define SWITCH_B01_BATTERY 1", "")
    (root/"test.c").write_text(native+native_checks)
    subprocess.run(["clang","-std=c11","-Wall","-Wextra","-Werror","-fsanitize=address,undefined","-g",str(root/"test.c"),"-o",str(root/"test")],check=True)
    subprocess.run([str(root/"test")],check=True)
