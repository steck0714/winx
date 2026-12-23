#include "../thermal-policy.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 SW_THERMAL_POLICY p={0};
 assert(!SwThermalSample(&p,1,85,100));
 for(unsigned i=1;i<5;++i)assert(!SwThermalSample(&p,1,85,100+i*10000000ULL));
 assert(!SwThermalSample(&p,1,85,50000100));
 assert(SwThermalSample(&p,1,85,100000100));
 assert(!SwThermalSample(&p,1,85,110000100));
 assert(SwThermalSample(&p,1,85,150000100)); /* failed OS request retries after 5 s */
 p.Requested=1;assert(!SwThermalSample(&p,1,120,250000100));
 for(unsigned invalid=0;invalid<3;++invalid){
  p=(SW_THERMAL_POLICY){0};assert(!SwThermalSample(&p,1,90,100));
  assert(!SwThermalSample(&p,1,90,50000100));
  assert(!SwThermalSample(&p,invalid?1:0,invalid==1?84:125,100000100));
  assert(p.Samples==0);
  assert(!SwThermalSample(&p,1,90,150000100));
 }
 puts("PASS: production thermal policy, 85C/3 spaced samples, error/cool/reset, no duplicate shutdown and bounded OS retry");
}
