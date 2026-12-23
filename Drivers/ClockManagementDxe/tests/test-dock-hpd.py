#!/usr/bin/env python3
"""Compile the real firmware HPD helper with an MMIO handoff model."""
from pathlib import Path
import subprocess,tempfile
source=(Path(__file__).resolve().parents[1]/'DockHpd.h').read_text()
source='\n'.join(l for l in source.splitlines() if not l.startswith('#include'))
pre=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#define STATIC static
#define VOID void
typedef uint32_t UINT32;typedef int EFI_STATUS;
enum {EFI_SUCCESS,EFI_UNSUPPORTED,EFI_NOT_READY,EFI_ACCESS_DENIED,EFI_DEVICE_ERROR};
typedef enum {WinxSwitchBoardUnknown,WinxSwitchBoardIcosa,WinxSwitchBoardIowa,WinxSwitchBoardHoag,WinxSwitchBoardAula} WINX_SWITCH_BOARD;
#define BIT1 (1u<<1)
#define BIT7 (1u<<7)
#define BIT15 (1u<<15)
#define BIT23 (1u<<23)
#define BIT26 (1u<<26)
static WINX_SWITCH_BOARD board,build;
static struct {WINX_SWITCH_BOARD Board;} WinxSwitchDetectBoard(void){return (typeof(WinxSwitchDetectBoard())){board};}
static int WinxSwitchBuildMatchesBoard(WINX_SWITCH_BOARD b){return b==build;}
static unsigned writes,fail;static uint32_t pin,cnf,oe,l,x,y;
static uint32_t *reg(uint32_t p){switch(p){case 0x7000319c:return &pin;case 0x6000d700:return &cnf;case 0x6000d710:return &oe;case 0x60006004:return &l;case 0x6000628c:return &x;case 0x600062a4:return &y;default:assert(0);return 0;}}
static uint32_t MmioRead32(uint32_t p){return *reg(p);}
static void MmioWrite32(uint32_t p,uint32_t v){assert(p==0x7000319c||p==0x6000d700||p==0x6000d710);if(++writes!=fail)*reg(p)=v;}
static void init(void){pin=0x8403;cnf=0xabcdefab;oe=0x12345002;l=BIT26;x=BIT23;y=BIT15;writes=fail=0;}
'''
post=r'''
int main(void){
 for(unsigned b=0;b<5;++b){init();board=build=b;EFI_STATUS s=WinxDockPrepareHpd();
  if(b==1||b==2||b==4){assert(s==0&&writes==3);assert((pin&0x45f)==0x50&&!(cnf&2)&&!(oe&2));assert((pin&~0x45f)==(0x8403&~0x45f)&&(cnf&~2u)==(0xabcdefab&~2u)&&(oe&~2u)==(0x12345002&~2u));}
  else assert(s==EFI_UNSUPPORTED&&!writes);
 }
 init();board=WinxSwitchBoardIowa;build=WinxSwitchBoardAula;assert(WinxDockPrepareHpd()==EFI_UNSUPPORTED&&!writes);build=board;
 for(unsigned i=0;i<3;++i){init();if(i==0)l=0;if(i==1)x=0;if(i==2)y=0;assert(WinxDockPrepareHpd()==EFI_NOT_READY&&!writes);}
 init();pin|=BIT7;assert(WinxDockPrepareHpd()==EFI_ACCESS_DENIED&&!writes);
 init();pin=(pin&~0x45f)|0x50|BIT7;assert(WinxDockPrepareHpd()==EFI_SUCCESS);
 for(unsigned i=1;i<=3;++i){init();fail=i;assert(WinxDockPrepareHpd()==EFI_DEVICE_ERROR);assert(pin==0x8403&&cnf==0xabcdefab&&oe==0x12345002);}
 puts("DP HPD handoff: real Icosa/Iowa/Aula only, cold reset proof, PCC1 DP/SFIO, unrelated pins preserved, lock rejection and three write failures restored PASS (model)");
}
'''
with tempfile.TemporaryDirectory(prefix='winx-dock-hpd-') as d:
 p=Path(d);(p/'test.c').write_text(pre+source+post)
 subprocess.run(['clang','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
