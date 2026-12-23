#!/usr/bin/env python3
"""Execute production board policy, register owner and accepted SoC hysteresis together."""
from pathlib import Path
import re,subprocess,tempfile
base=Path(__file__).resolve().parents[1]/'src';src=(base/'switchbattery.c').read_text()
m=re.search(r'^static NTSTATUS SwBatSetBqMode\(',src,re.M);b=src.index('{',m.start());e=b+1;d=1
while d:d+=(src[e]=='{')-(src[e]=='}');e+=1
mode=src[m.start():e]
pre=r'''
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <wchar.h>
#include "board_charge.h"
typedef uint8_t UCHAR,BOOLEAN;typedef uint16_t USHORT;typedef uint32_t ULONG,*PULONG;typedef int32_t LONG,NTSTATUS;typedef uint64_t ULONGLONG;typedef void VOID,*WDFIOTARGET;
#define TRUE 1
#define FALSE 0
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_NOT_READY -1
#define STATUS_NOT_SUPPORTED -2
#define STATUS_DEVICE_CONFIGURATION_ERROR -3
#define STATUS_DEVICE_DATA_ERROR -4
#define STATUS_INVALID_PARAMETER -5
#define IO_ERROR -6
#define RtlZeroMemory memset_zero
static void memset_zero(void*p,size_t n){memset(p,0,n);}
#define SWITCH_BOARD_CHARGING 1
#define BQ_PWR_ON 1
#define BQ_MODE_CHARGE 0x10
#define BQ_MODE_OTG 0x20
#define BQ_MODE_MASK 0x30
#define BQ_RESET_BITS 0xc0
#define BQ_INPUT_SRC 0
#define BQ_HIZ 0x80
#define BQ_VENDOR_PART 10
#define CHARGER_SYSSTAT 8
#define GAUGE_TEMP 8
#define GAUGE_REPSOC 6
#define GAUGE_VCELL 9
#define UsbcIdle 0
#define UsbcHost 1
struct device {
 WDFIOTARGET Gauge,Charger;
 unsigned PdBoard,Usbc,ChargeLimit;BOOLEAN Stopping,ChargeInhibited,ChargeLimitInitialized,SuspendChargeDisabled;
 NTSTATUS LastLimitStatus;
 SWBAT_BOARD_CHARGE_STATE BoardCharge;
};typedef struct device *PSWBAT_DEVICE;
static uint8_t bq[256];static uint16_t gauge[256];static ULONGLONG now=100000000;
static unsigned ops,fail_at,fail_always,after_effect,writes,writes_in,changes[256],traces;
static int fail(void){++ops;return fail_always || ops==fail_at;}
static ULONGLONG KeQueryInterruptTime(void){return now;}
static void SwBatTrace(const wchar_t *n,ULONG v){(void)n;(void)v;++traces;}
static NTSTATUS SwBatReadRegs(WDFIOTARGET t,UCHAR r,UCHAR *v,ULONG n){assert(t==(void*)1&&n==1);if(fail())return IO_ERROR;*v=bq[r];return 0;}
static NTSTATUS SwBatRead16(WDFIOTARGET t,UCHAR r,USHORT *v){assert(t==(void*)2);if(fail())return IO_ERROR;*v=gauge[r];return 0;}
static NTSTATUS SwBatWrite8(WDFIOTARGET t,UCHAR r,UCHAR v){
 assert(t==(void*)1);++writes;++changes[r];if(!r)++writes_in;
 assert(r==1||r==2||r==3||r==4||r==5||r==6); // no input-path or fuel-gauge writes
 int f=fail();if(!f||after_effect)bq[r]=v;return f?IO_ERROR:0;
}
'''
checks=r'''
static struct device reset(unsigned board){
 memset(bq,0,sizeof(bq));memset(gauge,0,sizeof(gauge));memset(changes,0,sizeof(changes));ops=fail_at=fail_always=after_effect=writes=writes_in=traces=0;now+=100000000;
 bq[0]=0x57;bq[1]=0x1a;bq[2]=0x60;bq[3]=0x11;bq[4]=board==1?0xcf:0xb3;bq[5]=0xba;bq[6]=0xeb;bq[8]=0x94;bq[10]=0x2f;
 gauge[0x21]=0xac;gauge[0x2e]=0x7fff;gauge[8]=25*256;gauge[9]=51200;gauge[6]=85*256;gauge[7]=95*256;gauge[0x17]=0x260;
 struct device x={.Gauge=(void*)2,.Charger=(void*)1,.PdBoard=board,.ChargeLimit=85,.BoardCharge={.Hold=1}};return x;
}
static void sample(struct device *d,int temp,unsigned soc){now+=30000000;gauge[8]=(USHORT)temp;gauge[6]=(USHORT)(soc*256);assert(SwBatApplyChargeLimit(d,soc)==0);}
int main(void){
 SWBAT_BOARD_CHARGE_PLAN p;
 unsigned controls=0;
 for(unsigned board=0;board<4;++board)for(int temp=-256;temp<=61*256;temp+=128)for(unsigned j=0;j<2;++j){
  assert(SwBatBoardChargePlan(board,temp,24,51,j,&p));assert(p.Current<=24&&p.Voltage<=51);assert(p.Hold==(temp<0||temp>50*256));
  assert(3504+16*p.Voltage<=(board==1?4320:4208));++controls;
 }
 assert(SwBatBoardChargePlan(1,48*256,24,51,0,&p)&&3504+16*p.Voltage==4080);
 assert(SwBatBoardChargePlan(0,2*256,24,44,0,&p)&&512+64*p.Current==1024);
 assert(SwBatBoardChargePlan(0,2*256,24,44,1,&p)&&512+64*p.Current==2048); // capped below 5x compensation
 assert(!SwBatBoardChargePlan(4,0,0,0,0,&p));
 for(unsigned board=0;board<4;++board){
  struct device d=reset(board);sample(&d,25*256,85);assert(!d.ChargeInhibited&&!d.BoardCharge.Hold&&(bq[1]&0x30)==0x10);
  assert((bq[5]&0xbe)==0x8a&&!(bq[6]&0xfc)&&bq[3]==0&&(bq[4]&3)==3&&!writes_in);
  assert(d.BoardCharge.Age==95*256&&d.BoardCharge.Cycles==0x260);
  sample(&d,51*256,85);assert(d.BoardCharge.Hold&&!(bq[1]&0x30));
  sample(&d,25*256,85);assert(!d.BoardCharge.Hold&&!d.ChargeInhibited&&(bq[1]&0x30)==0x10);
  sample(&d,25*256,95);assert(d.ChargeInhibited&&!(bq[1]&0x30));
  sample(&d,25*256,85);assert(d.ChargeInhibited);sample(&d,25*256,80);assert(!d.ChargeInhibited&&(bq[1]&0x30)==0x10);
 }
 struct device d=reset(1);bq[4]=(43<<2)|3;bq[2]=16<<2;sample(&d,25*256,40);assert((bq[4]>>2)==43&&(bq[2]>>2)==16);
 sample(&d,48*256,40);assert((bq[4]>>2)==36);sample(&d,25*256,40);assert((bq[4]>>2)==43); // own thermal write isn't mistaken for a new age cap
 bq[4]=(42<<2)|3;sample(&d,25*256,40);assert(d.BoardCharge.MaxVoltage==42);bq[4]=(51<<2)|3;sample(&d,25*256,40);assert((bq[4]>>2)==42);
 for(unsigned why=0;why<5;++why){d=reset(2);if(why==0)gauge[0]=2;else if(why==1)gauge[0]=8;else if(why==2)gauge[0x2e]=0x4000;else if(why==3)bq[2]|=1;else gauge[9]=0;
  assert(SwBatApplyChargeLimit(&d,40)<0&&d.BoardCharge.Hold&&!(bq[1]&0x30));assert(!changes[2]&&!changes[4]&&!writes_in);
 }
 d=reset(2);bq[10]=0;assert(SwBatApplyChargeLimit(&d,40)<0&&writes==0); // don't program an unknown chip
 d=reset(3);d.Usbc=UsbcHost;bq[1]=0x2b;sample(&d,55*256,40);assert(d.BoardCharge.Hold&&bq[1]==0x2b&&!writes);
 d=reset(2);sample(&d,25*256,40);unsigned steps=ops;
 for(unsigned after=0;after<2;++after)for(unsigned n=1;n<=steps;++n){
  d=reset(2);fail_at=n;after_effect=after;(void)SwBatApplyChargeLimit(&d,40);fail_at=0;
  // A valid later sample reconciles partially written limits and the SoC hold.
  sample(&d,25*256,40);assert((bq[1]&0x30)==0x10&&!d.BoardCharge.Hold&&!writes_in);
 }
 d=reset(2);sample(&d,25*256,40);unsigned prior=writes;assert(SwBatUpdateBoardCharge(&d)==0&&writes==prior);
 d.ChargeLimit=0;sample(&d,-1,40);assert(d.BoardCharge.Hold&&!(bq[1]&0x30)); // user limit OFF doesn't bypass thermal
 printf("Board charging: %u band/JEITA controls, four runtime owners, SoC composition, inherited/external ceilings, calibration/POR/OTG and %u fault positions x2 PASS\n",controls,steps);
}
'''
with tempfile.TemporaryDirectory(prefix='board-charge-') as t:
 p=Path(t)/'test.c';p.write_text(pre+mode+'\n#include "board_charge_io.h"\n#include "charge_limit.h"\n'+checks)
 subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(base),str(p),'-o',str(Path(t)/'test')],check=True)
 subprocess.run([str(Path(t)/'test')],check=True)
