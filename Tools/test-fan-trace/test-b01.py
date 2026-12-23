#!/usr/bin/env python3
"""Exercise actual B01 fan entrypoints and reject wrong boards without writes."""
from pathlib import Path
import json,os,subprocess,sys,tempfile
here=Path(__file__).resolve().parent
repo=here.parents[1]
def run(binary,args):
 p=subprocess.run([str(binary),*args],text=True,capture_output=True,check=True)
 rows=p.stdout.splitlines();writes=[line for line in rows if line.startswith('W ')]
 before={int(t[1],16):int(t[2],16) for l in rows if (t:=l.split()) and t[0]=='I'}
 after={int(t[1],16):int(t[2],16) for l in rows if (t:=l.split()) and t[0]=='S'}
 status=int(next(l for l in rows if l.startswith('# status')).split()[2])
 return before,after,writes,status
with tempfile.TemporaryDirectory() as temp:
 out=Path(temp);count=0
 for board,odm in [('IOWA',0x10000),('AULA',0x40000)]:
  binary=out/board
  cmd=['c++','-std=gnu++17','-x','c++','-O1','-w','-fshort-wchar','-DSWITCH_B01_GPU_FAN=1','-DSWITCH_BOARD_'+board+'=1',
       '-I'+str(here/'shim/edk2'),'-I'+str(here/'shim/common'),'-I'+str(repo/'Include'),
       str(here/'main_fan.cpp'),str(here/'regmodel.cpp'),str(repo/'Drivers/FanDxe/FanDxe.c'),str(repo/'Library/GpioLib/GpioLib.c'),'-o',str(binary)]
  subprocess.run(cmd,check=True)
  for hid,actual in [(0x2120,odm),(0x2110,4),(0x2120,0x20000),(0x2120,odm|4),(0x2120,0),(0x2120,0x40000 if board=='IOWA' else 0x10000)]:
   for clock in ['on','off','rst','noclk']:
    before,after,writes,status=run(binary,['--hidrev='+hex(hid),'--odm4='+hex(actual),'--pwm-clk='+clock,'--gpio-rand=1','--duty=76'])
    if hid==0x2120 and actual==odm:
     assert status==0 and after[0x7000a010]==0x80a00000
     assert before[0x7000a000]==after[0x7000a000] # No LCD/OLED brightness writes.
    else:assert status==3 and not writes
    count+=1
 print(f'PASS: {count} Iowa/Aula fan profile and clock-state controls; PWM0 untouched (host model)')
