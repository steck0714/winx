# Audio 1.0.0.11 candidate

The previous PAUSE path returned success without a PAUSED acknowledgement;
STOP wrote CMD=0 and could immediately free a buffer still visible to ADMA.
The same issue existed in the private diagnostic-tone buffer. The candidate
checks Tegra210 STATUS.PAUSED and STATUS.XFER_EN with bounded waits, preserves
the previous software state on failure, and serializes passive controls without
holding the position spinlock throughout a hardware wait.

If stop cannot be confirmed, the single render buffer and its PortCls allocator
reference remain owned after FreeAudioBuffer, final stream Release and PnP
removal. A precreated IoCreateSystemThread pins the miniport DRIVER_OBJECT until
clean retirement; it does not pin the FDO or poll. Unresolved hardware disables
reuse and retains this bounded memory until reboot or a confirmed later stop.
The original PortCls allocation and MmWriteCombined path remain unchanged.

Local acceptance: actual-source tests cover 14 delayed/failing handshake,
allocation, final-release, PnP, tone and concurrency cases under ASan/UBSan and
TSan. The existing Run100 control and complete ARM64 SYS build also pass.
The host substitutes registers, PortCls and I/O-manager references. They are
not physical fault injection or Windows acceptance. Signing, deployment and
baseline promotion are pending. No sound-quality or performance improvement
is claimed; the earlier 100 ms diagnostic removal is a separate accepted change.

Run `python3 tests/test-dma-retirement.py --out <evidence>` from this directory;
add `--sanitizer thread` for the concurrent-access check. Complete target build
uses `build-arm64.sh` with WDK_INCLUDE, SDK_INCLUDE and WDK_LIB. The loaded
candidate writes DriverVersion=11 in its existing diagnostic parameters.

Register and lifetime references:

- [Tegra210 ADMA stop/pause implementation](https://github.com/torvalds/linux/blob/v6.12/drivers/dma/tegra210-adma.c)
- [IoCreateSystemThread image reference](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/nf-wdm-iocreatesystemthread)
- [PortCls MDL release](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/portcls/nf-portcls-iportwavertstream-freepagesfrommdl)
