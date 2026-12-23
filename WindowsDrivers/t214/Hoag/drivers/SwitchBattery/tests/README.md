# SwitchBattery controls

`test-suspend-queries.py` extracts the real class callbacks, suspend handling and charge policy. It covers a query queued before suspend but acquiring the lock afterward, stopped status/temperature queries, static metadata, normal D0, tags/buffer boundaries and I2C errors. Run from the repository root:

```sh
python3 drivers/SwitchBattery/tests/test-suspend-queries.py
```

It uses Clang, pthreads, ASan and UBSan. The same control rejects the previous source at the stopped-query assertion. Existing charge policy, IRP ownership, PD-current selection, charge-limit and telemetry controls are retained.

`battery-protocol-probe.c` is the exact source of the native ARM64 client used for the November 29 hardware acceptance (source SHA-256 `a790ace1da55ae41a76d656cfb031e8283b34edd6eab93846f6df8a2355d32a9`). It issues standard battery-class and private query IOCTLs, with bounded cancellation; it has no setter or driver-install operation. Normal driver query behavior may still reevaluate its existing charge-limit policy. An LLVM-MinGW ARM64 build from the repository root is:

```sh
aarch64-w64-mingw32-clang -std=c11 -O2 -Wall -Wextra -Werror \
  -Wl,--no-insert-timestamp -Idrivers/SwitchBattery/src \
  drivers/SwitchBattery/tests/battery-protocol-probe.c \
  -o battery-protocol-probe.exe
```

On Windows, `contract` checks the compiled ABI, `exit7` deliberately returns 7 to validate a runner, `check` checks valid queries plus invalid tags/short outputs, and `observe 30` reopens the device for each sample during a 30-second observation. The observer retains failed samples; do not treat its final exit code alone as a complete acceptance gate.

The accepted run observed 112 samples: 111 successful, one `ERROR_FILE_NOT_FOUND` at open during the battery devnode restart, then 103 consecutive successful samples. It separately checked query boundaries after restart and restored 1.0.0.14 before selecting the identical 1.0.0.15 package. See [full acceptance](suspend-query-acceptance-20261129.json) for exact runtime hashes, limitations and raw-receipt digests. No Windows reboot, long standby, complete charge cycle, optional three-connection BM92T path or performance gain is claimed by this run.

## Four-board candidate charging owner

The current candidate shares this source with the Icosa wrapper and the Iowa/Aula provider. `PdBoard` is checked against HIDREV and ODM4 once per assigned-resource epoch; a PD start does not reread the registry and change the board underneath its resources. Driver package 1.0.0.17 (Icosa/Hoag) and 1.0.0.3 (Iowa/Aula) retain the Battery15 class, charge-limit and telemetry IOCTL layouts.

`test-board-charge.py` compiles the production mode writer, board planner, register owner and charge-limit implementation together. It checks the four boards, signed Q8 temperature, both runtime JEITA percentages, inherited and externally lowered ICHG/VREG ceilings, cold/hot transitions composed with the 55/85% hysteresis, unknown calibration/POR/FORCE_20%, OTG ownership and partially completed I2C writes. The source owns only the documented BQ charging fields; it never resets the gauge, asserts REG00 HIZ or changes the input power policy to implement a charge hold. Hardware termination/recharge remains active, with source-matched 128mA precharge/termination and the existing eight-hour timer. Source firmware/board temperature thresholds are in `board_charge.h`.

The 2-second sampler is driven by the existing battery poll and guarded queries. Dx stops sampling and inhibits battery charging while retaining the external input path; restart obtains a fresh sample and reopens resource-hub targets closed by a resource rebalance. GPIO-backed B01 USB ownership is separate and is not replaced by a charging failure.

Battery version/aging cannot be inferred just from the board. The candidate preserves lower boot and external limits, records raw MAX17050 Age/Cycles, and does not interpret Atmosphere's still-named UnknownParameterX table as a decoded cycle curve. In that pinned reference, Aula's 3.072A low-SOC acceleration is a SleepCharge/ShutdownChargeMain rule; it is not applied in Windows S0. Calibration/model reset, a new OEM age curve, sleeping charge modes, physical temperature correlation, full charge cycles and all four boards' hardware acceptance are not claimed by these host tests.

## Dock protocol and shared SPB owner

`test-dock.c` runs the production BM92 protocol against explicit peer packets:
source/sink contracts, PS_RDY and DR_SWAP, generic and Nintendo discovery,
2/4-lane selection and fallback, Hub BUSY retries, old-Hub reporting, malformed
PDO/VDM lengths, inherited ownership, unplug and acknowledged stop. Successful
steps are replayed with every register operation failing before/after its
possible side effect (2,750 controls in the current fixture). There is no full
PD reset or guessed current/voltage on a failure.

`test-dock-io.py` compiles the production Windows integration with explicit
WDF/SPB/clock substitutes. It checks IRQ-lock coverage of alert/status/command
steps, retention of read-to-clear alerts across a later read failure, cached
48-byte status without new I2C requests, stale/Dx invalidation, bounded stop,
and retry with unresolved ownership retained. The real WDK ARM64 build checks
the callback and kernel types. These models do not execute Windows PnP or prove
physical electrical/DP/USB behavior.
