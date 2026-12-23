#!/usr/bin/env python3
"""Execute the actual AML ready-byte publisher and B01 GPIO handoff with failures."""
from pathlib import Path
import re,subprocess,tempfile
repo=Path(__file__).resolve().parents[3]
s=(repo/'Library/PlatformBootManagerLib/WindowsDevicePrepare.c').read_text()
a=s.index('EFI_STATUS\nWinxPrepareWindowsDevice');b=s.index('\n#endif',a);fn=s[a:b]
pre=r'''
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
typedef uint8_t UINT8,BOOLEAN;typedef uint32_t UINT32;typedef uint64_t UINT64;typedef uintptr_t UINTN;
typedef wchar_t CHAR16;typedef char CHAR8;typedef int EFI_STATUS;typedef void *EFI_HANDLE;typedef void VOID;
#define CONST const
#define STATIC static
#define TRUE 1
#define FALSE 0
#define EFI_SUCCESS 0
#define EFI_NOT_FOUND -1
#define EFI_COMPROMISED_DATA -2
#define EFI_OUT_OF_RESOURCES -3
#define EFI_ERROR(x) ((x)<0)
#define CopyMem memcpy
#define CompareMem memcmp
#define EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE 0x50434146u
#define MemoryFence() ((void)0)
typedef struct {UINT32 Signature,Length;UINT8 Checksum,Reserved[7];} EFI_ACPI_DESCRIPTION_HEADER;
typedef struct {UINT64 XsdtAddress;} EFI_ACPI_2_0_ROOT_SYSTEM_DESCRIPTION_POINTER;
typedef struct {EFI_ACPI_DESCRIPTION_HEADER Header;UINT32 Dsdt;UINT64 XDsdt;} EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE;
typedef int EFI_DEVICE_PATH_PROTOCOL;
static EFI_ACPI_2_0_ROOT_SYSTEM_DESCRIPTION_POINTER rsdp;
static struct {EFI_ACPI_DESCRIPTION_HEADER Header;UINT64 Entries[1];} xsdt;
static EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE fadt;
static union {EFI_ACPI_DESCRIPTION_HEADER Header;UINT8 Data[128];} dsdt;
static int gEfiAcpi20TableGuid,gImageHandle,loads,starts,unloads,fail_load,fail_start,fail_path;
static EFI_STATUS EfiGetSystemConfigurationTable(void *guid,void **out){(void)guid;*out=&rsdp;return 0;}
static UINT64 ReadUnaligned64(UINT64 *p){UINT64 v;memcpy(&v,p,8);return v;}
static EFI_DEVICE_PATH_PROTOCOL *FileDevicePath(void *v,wchar_t *p){assert(v&&p);return fail_path?NULL:malloc(sizeof(int));}
#define FreePool free
static EFI_STATUS load(BOOLEAN b,int h,EFI_DEVICE_PATH_PROTOCOL *p,void *x,UINTN n,EFI_HANDLE *out){(void)b;(void)h;(void)x;(void)n;assert(p);++loads;*out=&loads;return fail_load?-4:0;}
static EFI_STATUS start(EFI_HANDLE h,void *x,void *y){(void)x;(void)y;assert(h);++starts;return fail_start?-5:0;}
static EFI_STATUS unload(EFI_HANDLE h){assert(h);++unloads;return 0;}
static struct {EFI_STATUS(*LoadImage)(BOOLEAN,int,EFI_DEVICE_PATH_PROTOCOL*,void*,UINTN,EFI_HANDLE*);EFI_STATUS(*StartImage)(EFI_HANDLE,void*,void*);EFI_STATUS(*UnloadImage)(EFI_HANDLE);void(*Stall)(UINTN);} bs={load,start,unload,NULL},*gBS=&bs;
'''
checks=r'''
static UINT8 *tag;
static void init(void){
 memset(&dsdt,0,sizeof(dsdt));dsdt.Header.Length=sizeof(dsdt);tag=dsdt.Data+sizeof(dsdt.Header);
 memcpy(tag,"\x08XSTA\x0a\x10",7);
 fadt.Header.Signature=EFI_ACPI_2_0_FIXED_ACPI_DESCRIPTION_TABLE_SIGNATURE;fadt.Header.Length=sizeof(fadt);fadt.XDsdt=(UINTN)&dsdt;
 xsdt.Header.Length=sizeof(xsdt);xsdt.Entries[0]=(UINTN)&fadt;rsdp.XsdtAddress=(UINTN)&xsdt;
 loads=starts=unloads=fail_load=fail_start=fail_path=0;
}
static void checksum(void){UINT8 v=0;for(UINTN i=0;i<sizeof(dsdt);++i)v+=dsdt.Data[i];assert(v==0);}
'''
pins_pre=r'''
static UINT32 bus[64];
#define BASE_ADDR ((UINTN)bus)
#define CNFG 0
#define CAR_BASE 0x60006000u
#define BQ_ADDR 0x6b
#define BQ_REVISION 10
#define BQ_PWR_ON 1
#define BIT3 (1u<<3)
#define BIT4 (1u<<4)
#define BIT5 (1u<<5)
#define BIT12 (1u<<12)
static struct {UINTN a;UINT32 v;} regs[32];static unsigned nreg,writes,drop_at,saves,restores,restore_fail,read_fail,delay;
static UINT8 part,pwr;static UINT32 saved_config;
static UINT32 *reg(UINTN a){for(unsigned i=0;i<nreg;++i)if(regs[i].a==a)return &regs[i].v;assert(nreg<32);regs[nreg].a=a;return &regs[nreg++].v;}
static UINT32 MmioRead32(UINTN a){return *reg(a);}
static void MmioWrite32(UINTN a,UINT32 v){if(++writes!=drop_at)*reg(a)=v;}
static void MmioAndThenOr32(UINTN a,UINT32 m,UINT32 v){MmioWrite32(a,(MmioRead32(a)&m)|v);}
static void MmioAnd32(UINTN a,UINT32 m){MmioWrite32(a,MmioRead32(a)&m);}
static void MmioOr32(UINTN a,UINT32 v){MmioWrite32(a,MmioRead32(a)|v);}
static void R288SaveI2cController(volatile UINT32 *b){++saves;saved_config=b[0];}
static BOOLEAN R288LoadI2cConfig(void){return !restore_fail;}
static void R288RestoreI2cController(void){++restores;bus[0]=saved_config;}
static BOOLEAN R288Read8(UINT8 a,UINT8 r,UINT8 *v,UINT32 *status){assert(a==0x6b);*status=0;*v=r==10?part:pwr;return !read_fail;}
static void stall(UINTN n){assert(n==10000);++delay;}
'''
pins_checks=r'''
static void reset_pins(void){
 memset(regs,0,sizeof(regs));nreg=writes=drop_at=saves=restores=restore_fail=read_fail=delay=0;
 part=0x2f;pwr=0x1a;bus[0]=0x2468;bs.Stall=stall;
 *reg(CAR_BASE+0x10)=BIT12;*reg(CAR_BASE+4)=0;
 for(unsigned i=0;i<3;++i){*reg(mB01UsbGpio[i])=0xa5a500ff;*reg(mB01UsbGpio[i]+0x10)=0x5a5a00ff;*reg(mB01UsbGpio[i]+0x20)=0xc3c300ff;*reg(mB01UsbMux[i])=0x99;}
}
int main(void){
 init();assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")==0&&tag[6]==15&&loads==1&&starts==1&&unloads==1);checksum();
 fail_load=1;assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")<0&&tag[6]==16&&starts==1);checksum();
 fail_load=0;fail_start=1;assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")<0&&tag[6]==16&&unloads==2);checksum();
 fail_start=0;assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")==0);assert(WinxPrepareWindowsDevice(NULL,L"test","XSTA")<0&&tag[6]==16);checksum();
 fail_path=1;assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")<0&&tag[6]==16);checksum();
 init();memcpy(tag+10,tag,7);assert(WinxPrepareWindowsDevice(&loads,L"test","XSTA")<0&&loads==0);
 reset_pins();B01_USB_PINS pins={0};assert(B01UsbPreparePins(&pins)&&pins.Saved);assert(bus[0]==0x2468&&saves==1&&restores==1);unsigned steps=writes;
 assert(!(MmioRead32(mB01UsbGpio[0]+0x20)&BIT3)&&!(MmioRead32(mB01UsbGpio[1]+0x20)&BIT5));assert(!(MmioRead32(mB01UsbGpio[2]+0x10)&BIT4));
 B01UsbRestorePins(&pins);assert(!pins.Saved&&delay==1);
 for(unsigned i=0;i<3;++i){assert(MmioRead32(mB01UsbMux[i])==0x99);assert(MmioRead32(mB01UsbGpio[i])==0xa5a500ff);assert(MmioRead32(mB01UsbGpio[i]+0x10)==0x5a5a00ff);assert(MmioRead32(mB01UsbGpio[i]+0x20)==0xc3c300ff);}
 for(unsigned f=1;f<=steps;++f){reset_pins();drop_at=f;memset(&pins,0,sizeof(pins));(void)B01UsbPreparePins(&pins);B01UsbRestorePins(&pins);for(unsigned i=0;i<3;++i)assert(MmioRead32(mB01UsbMux[i])==0x99);}
 for(unsigned mode=0;mode<4;++mode){reset_pins();if(mode==0)pwr=0x2a;else if(mode==1)part=0;else if(mode==2)read_fail=1;else *reg(CAR_BASE+4)=BIT12;memset(&pins,0,sizeof(pins));assert(!B01UsbPreparePins(&pins)&&!pins.Saved&&writes==0);}
 puts("Firmware USB: repeat/failing AML publication + checksum; source-disabled GPIO handoff, pin rollback and inherited-owner rejection PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='board-usb-handoff-') as t:
 p=Path(t)/'test.c';p.write_text(pre+fn+checks+pins_pre+'\n#include "Drivers/UsbPowerAuditDxe/t214/b01-usb-pins.h"\n'+pins_checks)
 subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(repo),str(p),'-o',str(Path(t)/'test')],check=True)
 subprocess.run([str(Path(t)/'test')],check=True)
