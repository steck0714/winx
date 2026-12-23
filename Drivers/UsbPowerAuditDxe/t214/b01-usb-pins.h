/* SPDX-License-Identifier: GPL-2.0-only
 * Switchroot cf785c4: Modin/Fric pinmux + tegra210-nx-power-fixed.dtsi.
 * Firmware hands off disabled source supplies; Windows owns them via GpioClx.
 */
typedef struct {
  UINT32 Mux[3], Cnf[3], Oe[3], Out[3];
  BOOLEAN Saved;
} B01_USB_PINS;

STATIC CONST UINTN mB01UsbGpio[] = {0x6000D50C, 0x6000D208, 0x6000D208};
STATIC CONST UINTN mB01UsbMux[] = {0x70003228, 0x70003268, 0x70003264};
STATIC CONST UINT32 mB01UsbBit[] = {BIT3, BIT5, BIT4}; // PX3, PK5, PK4
STATIC CONST UINT32 mB01UsbPinmux[] = {4, 5, 0x59}; // PD/PD/PU+input+tristate

STATIC BOOLEAN B01UsbRestorePins (B01_USB_PINS *Pins)
{
  BOOLEAN Ok=TRUE;
  if (!Pins->Saved) return TRUE;
  for (UINTN I=0; I<3; ++I) {
    UINTN G=mB01UsbGpio[I]; UINT32 B=mB01UsbBit[I];
    // The charger was verified not in boost mode before any pin change.
    MmioAndThenOr32(G+0x20, ~B, Pins->Out[I]);
    MmioAndThenOr32(G+0x10, ~B, Pins->Oe[I]);
    MmioAndThenOr32(G, ~B, Pins->Cnf[I]);
    MmioWrite32(mB01UsbMux[I],Pins->Mux[I]);
    if (I==0 && Pins->Out[I]) gBS->Stall(10000);
    if (MmioRead32(mB01UsbMux[I])!=Pins->Mux[I] ||
        (MmioRead32(G)&B)!=Pins->Cnf[I] ||
        (MmioRead32(G+0x10)&B)!=Pins->Oe[I] ||
        (MmioRead32(G+0x20)&B)!=Pins->Out[I]) Ok=FALSE;
  }
  if (Ok) Pins->Saved=FALSE;
  return Ok;
}

STATIC BOOLEAN B01UsbPreparePins (B01_USB_PINS *Pins)
{
  UINT8 Part=0,Pwr=0; UINT32 Status=0;
  volatile UINT32 *Bus=(volatile UINT32 *)BASE_ADDR;
  // I2C1 is already clocked by the board preparation. Borrow its existing
  // bounded packet transport, restore it before leaving firmware ownership.
  if (!(MmioRead32(CAR_BASE+0x10)&BIT12) ||
      (MmioRead32(CAR_BASE+0x04)&BIT12)) return FALSE;
  R288SaveI2cController(Bus);
  Bus[CNFG]|=0x400U;
  BOOLEAN Ok=R288LoadI2cConfig() &&
      R288Read8(BQ_ADDR,BQ_REVISION,&Part,&Status) && (Part&0x38)==0x28 &&
      R288Read8(BQ_ADDR,BQ_PWR_ON,&Pwr,&Status) && !(Pwr&0x20);
  R288RestoreI2cController();
  // Do not tear down a firmware owner that is actively supplying VBUS.
  if (!Ok) return FALSE;
  for(UINTN I=0;I<3;++I){
    UINTN G=mB01UsbGpio[I];UINT32 B=mB01UsbBit[I];
    Pins->Mux[I]=MmioRead32(mB01UsbMux[I]);
    Pins->Cnf[I]=MmioRead32(G)&B;
    Pins->Oe[I]=MmioRead32(G+0x10)&B;
    Pins->Out[I]=MmioRead32(G+0x20)&B;
  }
  Pins->Saved=TRUE;
  // Disable VCONN before its 5.3 V source. PK4 remains input for Windows IRQ.
  MmioAnd32(mB01UsbGpio[1]+0x20,~BIT5);
  MmioAnd32(mB01UsbGpio[0]+0x20,~BIT3);
  for(UINTN I=0;I<3;++I){
    UINTN G=mB01UsbGpio[I];UINT32 B=mB01UsbBit[I];
    MmioAndThenOr32(G+0x10,~B,I==2?0:B);
    MmioOr32(G,B);
    MmioWrite32(mB01UsbMux[I],mB01UsbPinmux[I]);
    if(MmioRead32(mB01UsbMux[I])!=mB01UsbPinmux[I] ||
       (I<2 && (MmioRead32(G+0x20)&B)!=0) ||
       (MmioRead32(G)&B)!=B || (MmioRead32(G+0x10)&B)!=(I==2?0:B)){
      B01UsbRestorePins(Pins);return FALSE;
    }
  }
  return TRUE;
}
