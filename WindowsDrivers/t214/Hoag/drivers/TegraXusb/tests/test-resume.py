#!/usr/bin/env python3
"""Execute production Start/Stop to require a fresh Falcon ACK after every Dx."""
from pathlib import Path
import re,subprocess,tempfile
root=Path(__file__).resolve().parents[1];source=(root/'src/tegraxusb.c').read_text()
def function(n):
 m=re.search(r'^static NTSTATUS '+n+r'\(',source,re.M);b=source.index('{',m.start());e=b+1;depth=1
 while depth:depth+=(source[e]=='{')-(source[e]=='}');e+=1
 return source[m.start():e]
preamble=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
typedef uint32_t ULONG;typedef int NTSTATUS,BOOLEAN,WDF_POWER_DEVICE_STATE;
typedef struct {int64_t QuadPart;} LARGE_INTEGER;
typedef struct {BOOLEAN Hung,Notified;void *Interrupt;ULONG Messages;} SWUSB_DEVICE,*WDFDEVICE;
#define TRUE 1
#define FALSE 0
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define DECLARE_CONST_UNICODE_STRING(n,v) int n=0
#define STATUS_IO_TIMEOUT -1
#define STATUS_DEVICE_HARDWARE_ERROR -2
#define STATUS_SUCCESS 0
#define KernelMode 0
#define MAIL_IRQ (1u<<31)
#define TO_FALCON (1u<<27)
#define SwUsbEnableMessages 1
#define MailOwner 0xf0
#define MailIn 0xe8
#define MailCmd 0xe4
static ULONG owner,commands,waits;static int never_ack,lock;
static SWUSB_DEVICE *SwUsbDevice(WDFDEVICE d){return d;}
static void WdfInterruptAcquireLock(void *i){(void)i;assert(lock++==0);}
static void WdfInterruptReleaseLock(void *i){(void)i;assert(--lock==0);}
static ULONG Read(SWUSB_DEVICE *d,ULONG r){(void)d;assert(lock);return r==MailOwner?owner:0;}
static void Write(SWUSB_DEVICE *d,ULONG r,ULONG v){(void)d;assert(lock);if(r==MailOwner)owner=v;else if(r==MailIn){assert(v==1u<<24);++commands;}else assert(r==MailCmd&&v==(MAIL_IRQ|TO_FALCON));}
static int KeDelayExecutionThread(int m,int a,LARGE_INTEGER *d){(void)m;(void)a;assert(!lock&&d->QuadPart==-10000);++waits;if(!never_ack)owner=0;return 0;}
static void Trace(WDFDEVICE d,const int *n,ULONG v){(void)d;(void)n;(void)v;assert(!lock);}
'''
checks=r'''
int main(void){SWUSB_DEVICE d={0};assert(Start(&d,0)==0&&commands==1&&d.Notified);
 assert(Stop(&d,3)==0&&!d.Notified);assert(Start(&d,3)==0&&commands==2&&d.Notified);
 assert(Stop(&d,1)==0&&!d.Notified);assert(Start(&d,1)==0&&commands==3);
 d.Hung=1;assert(Start(&d,0)==STATUS_DEVICE_HARDWARE_ERROR);d.Hung=0;owner=3;assert(Start(&d,0)==STATUS_DEVICE_HARDWARE_ERROR);
 assert(Stop(&d,3)==0);owner=0;never_ack=1;waits=0;assert(Start(&d,3)==STATUS_IO_TIMEOUT&&waits==250&&!d.Notified);
 puts("XUSB production mailbox: fresh ACK after D1/D3, fault and bounded timeout PASS");}
'''
with tempfile.TemporaryDirectory(prefix='xusb-resume-') as t:
 p=Path(t)/'test.c';p.write_text(preamble+function('Start')+function('Stop')+checks)
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p),'-o',str(Path(t)/'test')],check=True)
 subprocess.run([str(Path(t)/'test')],check=True)
