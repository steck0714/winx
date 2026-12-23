// SPDX-License-Identifier: GPL-2.0-only
// Icosa/Iowa/Aula detachable rails, from Switchroot DTS cf785c4 and
// Hekate 8e1392df. This is not Hoag SIO. GpioClx owns detect/charge pins;
// these methods only hand the dedicated UART TX pads between GPIO and SFIO.
Device (JYC0)
{
    Name (_HID, "SWOA0910")
    Name (_UID, Zero)
    Name (_DEP, Package () { \_SB.GPI0, \_SB.FAN0 })
    Method (_STA, 0, NotSerialized) { Return (\_SB.GPU0._STA ()) }
    Name (_CRS, ResourceTemplate () {
        // Left UART-C, then right UART-B. Driver validates this IRQ order.
        Memory32Fixed (ReadWrite, 0x70006200, 0x40)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 78 }
        Memory32Fixed (ReadWrite, 0x70006040, 0x40)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 69 }
        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionInputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 25 }
        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionInputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 38 }
        GpioIo (Exclusive, PullDown, 0, 0, IoRestrictionOutputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 227 }
        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionInputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 48 }
        GpioIo (Exclusive, PullNone, 0, 0, IoRestrictionInputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 62 }
        GpioIo (Exclusive, PullDown, 0, 0, IoRestrictionOutputOnly, "\\_SB.GPI0", 0, ResourceConsumer, , ) { 83 }
    })
    OperationRegion (JCAR, SystemMemory, 0x60006000, 0x330)
    Field (JCAR, DWordAcc, NoLock, WriteAsZeros) {
        Offset (0x004), LRST, 32, HRST, 32,
        Offset (0x010), LCLK, 32, HCLK, 32,
        Offset (0x050), OSCV, 32, Offset (0x0A0), PLLP, 32,
        Offset (0x178), BSRC, 32, Offset (0x1A0), CSRC, 32,
        Offset (0x300), LRSE, 32, LRCL, 32, HRSE, 32, HRCL, 32,
        Offset (0x320), LCSE, 32, LCCL, 32, HCSE, 32, HCCL, 32
    }
    OperationRegion (JMUX, SystemMemory, 0x70003000, 0x264)
    Field (JMUX, DWordAcc, NoLock, Preserve) {
        Offset (0x0F4), BTXP, 32, BRXP, 32, BRTS, 32, BCTS, 32,
        CTXP, 32, CRXP, 32, CRTS, 32, CCTS, 32,
        Offset (0x1A4), LCHP, 32,
        Offset (0x248), LDET, 32, Offset (0x250), RDET, 32,
        Offset (0x260), RCHP, 32
    }
    OperationRegion (JGIO, SystemMemory, 0x6000D000, 0x18C)
    Field (JGIO, DWordAcc, NoLock, WriteAsZeros) {
        ACNF, 32, Offset (0x00C), DNRM, 32, AOEN, 32, Offset (0x020), AOUT, 32,
        Offset (0x08C), DCNF, 32, Offset (0x108), GNRM, 32, Offset (0x188), GCNF, 32
    }
    OperationRegion (JPMC, SystemMemory, 0x7000E400, 0xE8)
    Field (JPMC, DWordAcc, NoLock, Preserve) {
        Offset (0x044), NIOP, 32, Offset (0x0E4), PDET, 32
    }
    OperationRegion (JLIC, SystemMemory, 0x60004100, 0x30)
    Field (JLIC, DWordAcc, NoLock, WriteAsZeros) {
        Offset (0x01C), IFCL, 32, IENA, 32, IESE, 32, IECL, 32
    }
    Field (JLIC, DWordAcc, Lock, Preserve) {
        Offset (0x02C), , 5, BCLS, 1, , 8, CCLS, 1
    }
    Name (JOWN, Zero)

    Method (JPLL, 0, NotSerialized) {
        // Verify the inherited 38.4 MHz oscillator and 408 MHz PLLP.
        // Never change a shared PLL, rail, CPU or memory rate.
        Return (((OSCV & 0xFC000000) == 0x50000000) &&
                ((PLLP & 0xC8000000) == 0x48000000) &&
                ((PLLP & 0xFF) == 8) && (((PLLP >> 10) & 0xFF) == 85))
    }

    Method (JPWR, 1, Serialized) {
        If (_STA () != 0x0F) { Return (Zero) }
        If (Arg0 == 2) {
#if defined(SWITCH_BOARD_ICOSA)
            Return (0x4A430000)
#elif defined(SWITCH_BOARD_IOWA)
            Return (0x4A430002)
#elif defined(SWITCH_BOARD_AULA)
            Return (0x4A430003)
#else
            Return (Zero)
#endif
        }
        If (Arg0 == Zero) {
            If (!JOWN) { Return (One) }
            IECL = 0x4020
            LRSE = 0x80
            HRSE = 0x00800000
            LCCL = 0x80
            HCCL = 0x00800000
            BTXP = 0x50
            CTXP = 0x50
            If (!(LRST & 0x80) || !(HRST & 0x00800000) ||
                (LCLK & 0x80) || (HCLK & 0x00800000) || (IENA & 0x4020)) { Return (Zero) }
            JOWN = Zero
            Return (One)
        }
        If (Arg0 == One) {
            If (JOWN || !JPLL ()) { Return (Zero) }
            // FanDxe owns the shared battery 5V supply. Require its real
            // PA5 output and 1.8V GPIO pad preparation; never touch USB VBUS.
            If (((ACNF & AOEN & AOUT & 0x20) != 0x20) ||
                ((NIOP | PDET) & 0x00200000)) { Return (Zero) }
            JOWN = One // Retain cleanup responsibility before any write.
            IECL = 0x4020
            LRSE = 0x80
            HRSE = 0x00800000
            LCCL = 0x80
            HCCL = 0x00800000
            BSRC = 0x01000031
            CSRC = 0x01000031
            BTXP = 0x50
            CTXP = 0x50
            BRXP = 0x50
            CRXP = 0x50
            BRTS = Zero
            CRTS = Zero
            BCTS = 0x58
            CCTS = 0x58
            LDET = 0x50
            RDET = 0x50
            LCHP = 5
            RCHP = 0x6006
            GCNF = 0x0F00
            DCNF = 0x1E00
            LCSE = 0x80
            HCSE = 0x00800000
            Stall (2)
            LRCL = 0x80
            HRCL = 0x00800000
            BCLS = Zero
            CCLS = Zero
            IFCL = 0x4020
            IESE = 0x4020
            If ((LRST & 0x80) || (HRST & 0x00800000) ||
                !(LCLK & 0x80) || !(HCLK & 0x00800000) ||
                ((IENA & 0x4020) != 0x4020)) { Return (Zero) }
            Return (One)
        }
        If (!JOWN) { Return (Zero) }
        // GPIO connection is opened only after input mux is selected, and
        // closed before SFIO is restored. GpioClx leaves CNF in GPIO mode.
        If (Arg0 == 0x10) {
            CTXP = 0x50
            If ((CTXP & 0x7F) == 0x50) { Return (One) }
            Return (Zero)
        }
        If (Arg0 == 0x11) {
            BTXP = 0x50
            If ((BTXP & 0x7F) == 0x50) { Return (One) }
            Return (Zero)
        }
        If (Arg0 == 0x20) {
            DCNF = 0x0200
            CTXP = Zero
            If (!(DNRM & 2) && !(CTXP & 0x7F)) { Return (One) }
            Return (Zero)
        }
        If (Arg0 == 0x21) {
            GCNF = 0x0100
            BTXP = Zero
            If (!(GNRM & One) && !(BTXP & 0x7F)) { Return (One) }
            Return (Zero)
        }
        If ((Arg0 < 0x30) || (Arg0 > 0x33) || !JPLL ()) { Return (Zero) }
        Local0 = 0x01000031
        If (Arg0 & 2) { Local0 = 0x0100000F }
        // Caller has disabled IER and excluded its ISR before switching.
        // Only the selected UART is reset; the other rail keeps running.
        If (Arg0 & One) {
            IECL = 0x20
            LRSE = 0x80
            LCCL = 0x80
            BSRC = Local0
            LCSE = 0x80
            Stall (2)
            LRCL = 0x80
            IFCL = 0x20
            IESE = 0x20
            If ((LRST & 0x80) || !(LCLK & 0x80) || (BSRC != Local0)) { Return (Zero) }
        } Else {
            IECL = 0x4000
            HRSE = 0x00800000
            HCCL = 0x00800000
            CSRC = Local0
            HCSE = 0x00800000
            Stall (2)
            HRCL = 0x00800000
            IFCL = 0x4000
            IESE = 0x4000
            If ((HRST & 0x00800000) || !(HCLK & 0x00800000) || (CSRC != Local0)) { Return (Zero) }
        }
        Return (One)
    }
}
