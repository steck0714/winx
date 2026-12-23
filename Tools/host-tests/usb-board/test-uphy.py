#!/usr/bin/env python3
"""Compare unchanged PCIe PLLE/UPHY sequences and isolate the new USB caller."""
from pathlib import Path
import subprocess,re,tempfile
repo=Path(__file__).resolve().parents[3]
old=subprocess.check_output(['git','show','a2d86584e00f99474c192d82fcef861f2cd93a7f:Drivers/WifiBtApp/WifiPcie.h'],cwd=repo,text=True)
new=(repo/'Drivers/WifiBtApp/WifiPcie.h').read_text()
def fn(s,n):
 m=re.search(r'STATIC\s+(?:BOOLEAN|VOID)\s+'+n+r'\s*\(',s);b=s.index('{',m.start());d=1;e=b+1
 while d:d+=(s[e]=='{')-(s[e]=='}');e+=1
 return s[m.start():e]
preamble=r'''
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
typedef uint32_t UINT32;typedef uintptr_t UINTN;typedef wchar_t CHAR16;typedef int BOOLEAN;
#define STATIC static
#define CONST const
#define IN
#define VOID void
#define TRUE 1
#define FALSE 0
#define ARRAY_SIZE(a) (sizeof(a)/sizeof((a)[0]))
#define CAR_BASE 0x60006000u
#define PAD_ELPG_PROGRAM1 0x24
static UINT32 car[512],pad[512];
static unsigned board,wait_count,fail_wait,bad_pad,bad_clock,mUphyLanes=1;
static UINT32 trace[2048][3];static unsigned count;
static void rec(UINT32 a,UINT32 b,UINT32 c){assert(count<2048);trace[count][0]=a;trace[count][1]=b;trace[count++][2]=c;}
static UINT32 *reg(UINTN b,UINTN o){assert(o<2048&&o%4==0);return b==CAR_BASE?car+o/4:pad+o/4;}
static UINT32 Rd(UINTN b,UINTN o){return *reg(b,o);}
static void Wr(UINTN b,UINTN o,UINT32 v){
 rec(b,o,v);if(bad_clock&&b==CAR_BASE&&o==0x6d0)return;
 *reg(b,o)=v;
 if(b==CAR_BASE){if(o==0x448)car[0x364/4]|=v;if(o==0x438)car[0x35c/4]|=v;if(o==0x43c&&!bad_pad)car[0x35c/4]&=~v;}
}
static void Rm(UINTN b,UINTN o,UINT32 c,UINT32 s){Wr(b,o,(Rd(b,o)&~c)|s);}
static void Us(UINTN n){rec(0,n,0);}
#define Log(...) ((void)0)
static BOOLEAN PexIsB01(void){return board;}
static BOOLEAN WaitBits(UINTN b,UINTN o,UINT32 m,UINT32 v,UINTN time){assert(time>0&&time<=100000);if(++wait_count==fail_wait)return 0;*reg(b,o)=(*reg(b,o)&~m)|v;return 1;}
'''+''.join(f'#define BIT{i} (1u<<{i})\n' for i in range(32))
names=['PlleEnable','PlleHwSequence','PadctlUp','UphyWait','UphyEnable']
oldcode='\n'.join(fn(old,n) for n in names)
for n in names:oldcode=re.sub(r'\b'+n+r'\b','Old'+n,oldcode)
newcode=fn(new,'UphyEnable')
checks=r'''
static void reset(unsigned b,unsigned warm,unsigned f,unsigned bp,unsigned bc){
 memset(car,0,sizeof(car));memset(pad,0,sizeof(pad));memset(trace,0,sizeof(trace));
 board=b;fail_wait=f;bad_pad=bp;bad_clock=bc;count=wait_count=0;car[0x35c/4]=BIT14|BIT15;
 car[0x50/4]=5u<<28;
 if(warm){car[0x364/4]=BIT15;car[0x35c/4]=0;car[0x48c/4]=BIT24;car[0x51c/4]=BIT24;car[0xec/4]=BIT11;pad[0x360/4]=BIT15;}
}
int main(void){
 UINT32 saved[2048][3],oldcar[512],oldpad[512];unsigned cases=0;
 for(unsigned b=0;b<2;++b)for(unsigned warm=0;warm<2;++warm)for(unsigned f=0;f<7;++f){
  reset(b,warm,f,0,0);int a=OldPlleEnable()&&OldUphyEnable();unsigned n=count;memcpy(saved,trace,sizeof(trace));memcpy(oldcar,car,sizeof(car));memcpy(oldpad,pad,sizeof(pad));
  reset(b,warm,f,0,0);int c=PlleEnable()&&UphyEnable();assert(a==c&&count==n&&!memcmp(saved,trace,sizeof(trace))&&!memcmp(oldcar,car,sizeof(car))&&!memcmp(oldpad,pad,sizeof(pad)));++cases;
 }
 for(unsigned mode=1;mode<=2;++mode){
  reset(1,0,0,mode==1,mode==2);int a=OldPlleEnable()&&OldUphyEnable();unsigned n=count;memcpy(saved,trace,sizeof(trace));
  reset(1,0,0,mode==1,mode==2);int c=PlleEnable()&&UphyEnable();assert(!a&&!c&&count==n&&!memcmp(saved,trace,sizeof(trace)));++cases;
 }
 reset(1,0,0,0,0);pad[0x28/4]=0xa5a5a5a5;assert(PlleEnable()&&UphyPreparePll(FALSE));PlleHwSequence();
 for(unsigned i=0;i<count;++i)if(trace[i][0]==0x7009f000){assert(trace[i][1]!=0x460&&trace[i][1]!=0x47c&&trace[i][1]!=0x28);}
 assert(pad[0x28/4]==0xa5a5a5a5);
 printf("UPHY: %u old/new PCIe trace controls, plus B01 USB PLL without PCIe lane writes PASS\n",cases);
}
'''
with tempfile.TemporaryDirectory(prefix='uphy-trace-') as t:
 p=Path(t)/'test.c';p.write_text(preamble+'\n#include "Drivers/Common/TegraUphy.h"\n'+oldcode+'\n'+newcode+'\n'+checks)
 subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-unused-variable','-fsanitize=address,undefined','-I',str(repo),str(p),'-o',str(Path(t)/'test')],check=True)
 subprocess.run([str(Path(t)/'test')],check=True)
