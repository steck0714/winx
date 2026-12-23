#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check that battery-class callbacks cannot undo suspend or access stopped I2C."""
from pathlib import Path
import argparse
import hashlib
import json
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[3])
parser.add_argument("--out", type=Path)
args = parser.parse_args()
repo = args.repo.resolve()
source = repo / "drivers/SwitchBattery/src/switchbattery.c"
text = source.read_text()
# Model only the hardware and WDF scheduling boundary; execute the production
# callbacks and existing charge-limit fixture. This is not a WDF/ABI simulator.
temporary = tempfile.TemporaryDirectory(prefix="switch-battery-suspend-")
out = args.out or Path(temporary.name)
out.mkdir(parents=True, exist_ok=True)
def function(signature):
    start=text.index(signature);brace=text.index('{',start);end=brace+1;depth=1
    while depth:depth+=(text[end]=='{')-(text[end]=='}');end+=1
    return text[start:end]
fixture=(repo/'drivers/SwitchBattery/tests/test-charge-limit.c').read_text()
fixture=fixture[:fixture.index('static void assert_non_mode_regs_intact(')]
extra='''
typedef int32_t LONG;
typedef int16_t SHORT;typedef wchar_t WCHAR;
typedef struct {ULONG PowerState,Capacity,Voltage;LONG Rate;} BATTERY_STATUS,*PBATTERY_STATUS;
typedef struct {ULONG Flags,LastStatus;} TELEMETRY;
typedef struct {ULONG Capabilities;UCHAR Technology,Chemistry[4];ULONG DesignedCapacity,FullChargedCapacity,DefaultAlert1,DefaultAlert2,CriticalBias,CycleCount;} BATTERY_INFORMATION;
typedef struct {ULONG Granularity,Capacity;} BATTERY_REPORTING_SCALE;
typedef enum {BatteryInformation,BatteryGranularityInformation,BatteryTemperature,BatteryEstimatedTime,BatteryDeviceName,BatteryManufactureName,BatteryUniqueID} BATTERY_QUERY_INFORMATION_LEVEL;
#define BATTERY_TAG 1u
#define STATUS_NO_SUCH_DEVICE ((NTSTATUS)0xC000000Eu)
#define STATUS_BUFFER_TOO_SMALL ((NTSTATUS)0xC0000023u)
#define STATUS_INVALID_DEVICE_REQUEST ((NTSTATUS)0xC0000010u)
#define BATTERY_UNKNOWN_RATE 0x80000000u
#define BATTERY_UNKNOWN_TIME 0xffffffffu
#define BATTERY_SYSTEM_BATTERY 0x80000000u
#define BATTERY_CAPACITY_RELATIVE 0x40000000u
#define BATTERY_POWER_ON_LINE 1u
#define BATTERY_DISCHARGING 2u
#define BATTERY_CHARGING 4u
#define GAUGE_TEMP 0x08u
#define SwBatLite 1u
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define RtlCopyMemory(dst,src,n) memcpy((dst),(src),(n))
static unsigned g_reads;
static int g_fail_read;
'''
extra=extra.replace('#define SwBatLite 1u','#include "'+str(repo/'drivers/SwitchBattery/src/usb_pd.h')+'"')
fixture=fixture.replace('typedef enum _USBC_STATE',extra+'\ntypedef enum _USBC_STATE',1)
fixture=fixture.replace('    WDFIOTARGET Gauge;','    void *Lock,*Timer,*UsbcTimer;\n    BOOLEAN PdConfigured;ULONG PdBoard;\n    TELEMETRY Telemetry;BATTERY_STATUS Last;\n    WDFIOTARGET Gauge;',1)
fixture=fixture.replace('    assert(Target != NULL && Length == 1', '    ++g_reads;\n    assert(Target != NULL && Length == 1',1)
fixture=fixture.replace('    assert(Target != NULL);','    ++g_reads;\n    if (g_fail_read) return STATUS_IO_DEVICE_ERROR;\n    assert(Target != NULL);',1)
fixture=fixture.replace('    assert(0 && "unexpected gauge register");','    if(Register==GAUGE_TEMP){*Value=25u*256u;return STATUS_SUCCESS;}\n    assert(0 && "unexpected gauge register");',1)
start=fixture.index('static NTSTATUS SwBatSetBqMode(');end=fixture.index('#include "../src/charge_limit.h"',start)
fixture=fixture[:start]+function('static NTSTATUS SwBatSetBqMode(')+'\n\n'+fixture[end:]
fixture=fixture.replace('#include "../src/charge_limit.h"','#include "'+str(repo/'drivers/SwitchBattery/src/charge_limit.h')+'"')
support=r'''
#include <pthread.h>
typedef SWBAT_DEVICE *WDFDEVICE;
static SWBAT_DEVICE *SwBatGetDevice(WDFDEVICE d){return d;}
static unsigned locked;
static pthread_mutex_t io_mutex=PTHREAD_MUTEX_INITIALIZER,gate_mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate_cond=PTHREAD_COND_INITIALIZER;
static _Thread_local int gate_this_query;
static int query_queued,allow_query;
static void WdfWaitLockAcquire(void *l,void *timeout){
 (void)l;(void)timeout;
 if(gate_this_query){
  assert(!pthread_mutex_lock(&gate_mutex));query_queued=1;assert(!pthread_cond_signal(&gate_cond));
  while(!allow_query)assert(!pthread_cond_wait(&gate_cond,&gate_mutex));
  assert(!pthread_mutex_unlock(&gate_mutex));gate_this_query=0;
 }
 assert(!pthread_mutex_lock(&io_mutex));assert(!locked);locked=1;
}
static void WdfWaitLockRelease(void *l){(void)l;assert(locked);locked=0;assert(!pthread_mutex_unlock(&io_mutex));}
static void WdfTimerStop(void *t,BOOLEAN wait){(void)t;assert(wait);}
static void SwBatSampleTelemetry(PSWBAT_DEVICE d,USHORT v){(void)d;(void)v;}
'''
checks=r'''
struct queued_query {SWBAT_DEVICE *device;NTSTATUS result;BATTERY_STATUS status;};
static void *query_thread(void *context){
 struct queued_query *q=context;gate_this_query=1;
 q->result=SwBatQueryStatus(q->device,BATTERY_TAG,&q->status);return NULL;
}
int main(void){
 SWBAT_DEVICE d;BATTERY_STATUS status={0};SWBAT_CHARGE_LIMIT_STATUS private_status;
 BOOLEAN notify=FALSE;reset_fixture(&d,84);
 assert(SwBatSetChargeLimitValue(&d,SWBAT_CHARGE_LIMIT_HIGH,&notify)==STATUS_SUCCESS);
 ULONG kelvin=0,returned=0;
 assert(SwBatQueryInformation(&d,BATTERY_TAG,BatteryTemperature,0,&kelvin,sizeof(kelvin),&returned)==STATUS_SUCCESS);
 assert(kelvin==2982&&returned==sizeof(kelvin));
 assert(SwBatEvtSelfManagedIoSuspend(&d)==STATUS_SUCCESS);
 assert(d.Stopping&&d.SuspendChargeDisabled&&(g_bq[BQ_PWR_ON]&BQ_MODE_MASK)==BQ_MODE_DISABLED);
 unsigned before=g_bq_writes;g_reads=0;
 NTSTATUS private_result=SwBatQueryChargeLimitStatus(&d,&private_status);
 assert(private_result==STATUS_DEVICE_NOT_READY&&g_reads==0&&g_bq_writes==before);
 NTSTATUS class_result=SwBatQueryStatus(&d,BATTERY_TAG,&status);
 printf("{\"stopping\":%s,\"private_query_status\":%d,\"class_query_status\":%d,\"class_hardware_reads\":%u,\"class_charger_writes\":%u,\"charge_mode_after\":%u,\"suspend_hold_after\":%s}\n",
  d.Stopping?"true":"false",private_result,class_result,g_reads,g_bq_writes-before,
  g_bq[BQ_PWR_ON]&BQ_MODE_MASK,d.SuspendChargeDisabled?"true":"false");
 {
  assert(class_result==STATUS_DEVICE_NOT_READY&&g_reads==0&&g_bq_writes==before);
  assert((g_bq[BQ_PWR_ON]&BQ_MODE_MASK)==BQ_MODE_DISABLED&&d.SuspendChargeDisabled);
 }
 g_reads=0;kelvin=0x1234;returned=0;
 NTSTATUS temp_result=SwBatQueryInformation(&d,BATTERY_TAG,BatteryTemperature,0,&kelvin,sizeof(kelvin),&returned);
 printf("{\"case\":\"temperature_while_stopping\",\"status\":%d,\"hardware_reads\":%u,\"returned\":%u}\n",temp_result,g_reads,returned);
 assert(temp_result==STATUS_DEVICE_NOT_READY&&g_reads==0&&returned==0&&kelvin==0x1234);
 BATTERY_INFORMATION info;g_reads=0;
 assert(SwBatQueryInformation(&d,BATTERY_TAG,BatteryInformation,0,&info,sizeof(info),&returned)==STATUS_SUCCESS);
 assert(returned==sizeof(info)&&g_reads==0);
 // Metadata stays available while stopped; D0 hardware reads still work.
 d.Stopping=FALSE;assert(SwBatQueryStatus(&d,BATTERY_TAG,&status)==STATUS_SUCCESS);
 assert(!d.SuspendChargeDisabled&&(g_bq[BQ_PWR_ON]&BQ_MODE_MASK)==BQ_MODE_CHARGE);
 assert(SwBatQueryInformation(&d,BATTERY_TAG,BatteryTemperature,0,&kelvin,sizeof(kelvin),&returned)==STATUS_SUCCESS);
 assert(kelvin==2982);
 // Invalid tags do not touch hardware; buffer sizing remains available.
 g_reads=0;before=g_bq_writes;
 assert(SwBatQueryStatus(&d,BATTERY_TAG+1,&status)==STATUS_NO_SUCH_DEVICE);
 assert(SwBatQueryInformation(&d,BATTERY_TAG+1,BatteryTemperature,0,&kelvin,sizeof(kelvin),&returned)==STATUS_NO_SUCH_DEVICE);
 assert(g_reads==0&&g_bq_writes==before&&returned==0);
 assert(SwBatQueryInformation(&d,BATTERY_TAG,BatteryInformation,0,&info,1,&returned)==STATUS_BUFFER_TOO_SMALL);
 assert(returned==sizeof(info)&&g_reads==0);
 // Read failures propagate without publishing stale status/temperature.
 BATTERY_STATUS prior=d.Last;memset(&status,0x5a,sizeof(status));
 BATTERY_STATUS sentinel=status;g_fail_read=1;
 assert(SwBatQueryStatus(&d,BATTERY_TAG,&status)==STATUS_IO_DEVICE_ERROR);
 assert(!memcmp(&d.Last,&prior,sizeof(prior))&&!memcmp(&status,&sentinel,sizeof(status)));
 kelvin=0x1234;
 assert(SwBatQueryInformation(&d,BATTERY_TAG,BatteryTemperature,0,&kelvin,sizeof(kelvin),&returned)==STATUS_IO_DEVICE_ERROR);
 assert(kelvin==0x1234&&returned==0&&g_bq_writes==before);g_fail_read=0;
 // A query arriving before suspend but acquiring its lock afterwards must
 // see the new state. An unsafe check outside the lock would miss this case.
 reset_fixture(&d,84);assert(SwBatSetChargeLimitValue(&d,SWBAT_CHARGE_LIMIT_HIGH,&notify)==STATUS_SUCCESS);
 query_queued=allow_query=0;struct queued_query q={.device=&d};pthread_t thread;
 assert(!pthread_create(&thread,NULL,query_thread,&q));
 assert(!pthread_mutex_lock(&gate_mutex));
 while(!query_queued)assert(!pthread_cond_wait(&gate_cond,&gate_mutex));
 assert(!pthread_mutex_unlock(&gate_mutex));
 assert(SwBatEvtSelfManagedIoSuspend(&d)==STATUS_SUCCESS);g_reads=0;before=g_bq_writes;
 assert(!pthread_mutex_lock(&gate_mutex));allow_query=1;assert(!pthread_cond_signal(&gate_cond));assert(!pthread_mutex_unlock(&gate_mutex));
 assert(!pthread_join(thread,NULL));
 printf("{\"case\":\"query_queued_before_suspend\",\"status\":%d,\"hardware_reads\":%u,\"charger_writes\":%u,\"suspend_hold\":%s}\n",q.result,g_reads,g_bq_writes-before,d.SuspendChargeDisabled?"true":"false");
 assert(q.result==STATUS_DEVICE_NOT_READY&&g_reads==0&&g_bq_writes==before&&d.SuspendChargeDisabled);
}
'''
c=out/'probe.c';c.write_text(fixture+support+'\n'+function('static NTSTATUS SwBatReadStatus(')+'\n'+function('NTSTATUS SwBatQueryStatus(')+'\n'+function('static NTSTATUS SwBatReturn(')+'\n'+function('NTSTATUS SwBatQueryInformation(')+'\n'+function('NTSTATUS SwBatEvtSelfManagedIoSuspend(')+'\n'+checks)
cmd=['clang','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-function','-pthread','-fsanitize=address,undefined','-fno-sanitize-recover=all',str(c),'-o',str(out/'probe')]
p=subprocess.run(cmd,capture_output=True,text=True);(out/'build.stdout').write_text(p.stdout);(out/'build.stderr').write_text(p.stderr);p.check_returncode()
p=subprocess.run([str(out/'probe')],capture_output=True,text=True);(out/'run.jsonl').write_text(p.stdout);(out/'run.stderr').write_text(p.stderr);p.check_returncode()
data={'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'charge_header_sha256':hashlib.sha256((repo/'drivers/SwitchBattery/src/charge_limit.h').read_bytes()).hexdigest(),'probe_sha256':hashlib.sha256(c.read_bytes()).hexdigest(),'argv':cmd,'exit_code':p.returncode,'observations':[json.loads(x) for x in p.stdout.splitlines()],
      'expected_fixed':True,'scope':'Production suspend, status/information callbacks and charge policy with fake I2C. Stopped callbacks reject hardware access; static metadata, D0, invalid tags, short buffers and I2C failure remain covered. Not a physical fault or old-reboot causality proof.'}
(out/'receipt.json').write_text(json.dumps(data,indent=2)+'\n');print(json.dumps(data['observations'],indent=2));temporary.cleanup()
