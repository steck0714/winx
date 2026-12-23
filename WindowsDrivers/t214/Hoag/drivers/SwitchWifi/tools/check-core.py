#!/usr/bin/env python3
"""Test msgbuf and build an ARM64 KMDF transport library, not a driver package."""
import argparse
from pathlib import Path
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--cc", default="clang", help="LLVM clang executable")
parser.add_argument("--wdk-include", type=Path, required=True,
                    help="WDK Include/<version> containing km/crt and shared")
parser.add_argument("--sdk-include", type=Path,
                    help="SDK Include/<version> if extracted separately from the WDK")
parser.add_argument("--kmdf-include", type=Path,
                    help="KMDF headers; defaults to WDK Include/wdf/kmdf/1.33")
parser.add_argument("--out", type=Path, required=True)
parser.add_argument("--build-only", action="store_true", help="cross-compile without running host controls")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
args.out.mkdir(parents=True, exist_ok=True)
sources = [root / "core/msgbuf_data.c", root / "core/msgbuf_ring.c", root / "core/msgbuf_control.c",
           root / "core/phy_rates.c", root / "core/rx_metadata.c", root / "core/receive_filter.c", root / "core/pci_intx.c", root / "core/station_frame.c", root / "core/station_security.c"]
common = [args.cc, "-std=c11", "-Wall", "-Wextra", "-Werror"]
if not args.build_only:
    for name in ("data", "ring", "control", "erom", "nvram", "rates", "escan", "frame", "security", "metadata", "filter", "intx"):
        test = args.out / f"test-msgbuf-{name}"
        subprocess.run(common + ["-g", "-O1", "-fsanitize=address,undefined",
            "-fno-sanitize-recover=all", *map(str, sources), str(root / f"tests/test_{name}.c"),
            "-o", str(test)], check=True)
        subprocess.run([str(test)], check=True)
    # Compile the production Windows receive/join/indication bodies with a host
    # platform shim. SDK layout and the complete driver are cross-compiled below.
    station = (root / "windows/station_data.c").read_text()
    receive_functions = []
    for name in ("RecycleRx", "DropReady", "RxComplete", "SwifiDataBeginJoin", "SwifiDataLink", "AdvanceRx"):
        start = station.index("VOID " + name + "(")
        brace = station.index("{", start)
        end, depth = brace + 1, 1
        while depth:
            depth += (station[end] == "{") - (station[end] == "}")
            end += 1
        receive_functions.append(station[start:end])
    (args.out / "receive-path-under-test.inc").write_text("\n\n".join(receive_functions) + "\n")
    receive_test = args.out / "test-receive-reconnect"
    subprocess.run(common + ["-g", "-O1", "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all", "-I" + str(args.out), *map(str, sources),
        str(root / "tests/test_receive_reconnect.c"), "-o", str(receive_test)], check=True)
    subprocess.run([str(receive_test)], check=True)
    join = (root / "windows/join.c").read_text()
    join_functions = []
    for signature in ("static NTSTATUS LinkIsDown(", "static VOID ConfirmLinkDown(", "static VOID JoinTimeout("):
        start = join.index(signature)
        brace = join.index("{", start)
        end, depth = brace + 1, 1
        while depth:
            depth += (join[end] == "{") - (join[end] == "}")
            end += 1
        join_functions.append(join[start:end])
    (args.out / "join-timeout-under-test.inc").write_text("\n\n".join(join_functions) + "\n")
    join_test = args.out / "test-join-timeout"
    subprocess.run(common + ["-g", "-O1", "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all", "-I" + str(args.out),
        str(root / "tests/test_join_timeout.c"), "-o", str(join_test)], check=True)
    subprocess.run([str(join_test)], check=True)
    subprocess.run([sys.executable, root / "tests/test-report.py", "--cc", args.cc], check=True)
    subprocess.run([sys.executable, root / "tests/test-dma-owner.py", "--cc", args.cc,
                    "--out", args.out / "dma-owner-host"], check=True)
kmdf = args.kmdf_include or args.wdk_include.parent / "wdf/kmdf/1.33"
kernel_cc = Path(args.cc).with_name("clang-cl" + Path(args.cc).suffix)
kernel_flags = [str(kernel_cc), "--target=aarch64-pc-windows-msvc", "/c",
    "/kernel", "/GS-", "/Zl", "/O2", "/W4", "/WX",
    "-Wno-unused-parameter", "-Wno-microsoft-anon-tag", "-Wno-ignored-pragma-intrinsic",
    "-Wno-pragma-pack", "-Wno-invalid-token-paste", "-Wno-unknown-pragmas",
    "-Wno-ignored-attributes", "-Wno-nonportable-include-path",
    "/D_ARM64_", "/D_WIN64", "/D_KERNEL_MODE",
    "/DKMDF_VERSION_MAJOR=1", "/DKMDF_VERSION_MINOR=33",
    "/DNTDDI_VERSION=0x0A00000C", "/D_WIN32_WINNT=0x0A00",
    f"/imsvc{args.wdk_include / 'km/crt'}", f"/imsvc{args.wdk_include / 'km'}",
    f"/imsvc{(args.sdk_include or args.wdk_include) / 'shared'}", f"/imsvc{kmdf}",
    f"/imsvc{args.wdk_include / 'shared'}",
    f"/imsvc{(args.sdk_include or args.wdk_include) / 'shared/netcx/shared/1.0'}",
    f"/imsvc{args.wdk_include / 'km/wificx/1.0'}",
    f"/imsvc{args.wdk_include / 'km/wlan/2.0'}",
    f"/imsvc{args.wdk_include / 'km/netcx/kmdf/adapter/2.2'}"]
objects = []
for source in sources + [root / "windows/dma_owner.c", root / "windows/transport.c", root / "windows/resources.c",
                        root / "windows/chip.c", root / "windows/shared.c",
                        root / "windows/control.c", root / "windows/lifecycle.c",
                        root / "windows/firmware.c", root / "windows/capabilities.c",
                        root / "windows/requests.c", root / "windows/tlv_memory.cpp",
                        root / "windows/scan.c", root / "windows/scan_firmware.c",
                        root / "windows/report.c", root / "windows/station_filter.c", root / "windows/station_data.c", root / "windows/adapter.c", root / "windows/device.c",
                        root / "windows/join.c", root / "windows/join_firmware.c", root / "windows/station_keys.c"]:
    obj = args.out / (source.stem + ".obj")
    # On macOS, an absolute /Users/... path otherwise looks like clang-cl /U.
    cxx_flags = ["/GR-"] if source.suffix == ".cpp" else []
    subprocess.run(kernel_flags + cxx_flags + [f"/Fo{obj}", "--", str(source)], check=True)
    if obj.read_bytes()[:2] != b"\x64\xaa":
        sys.exit(f"The cross-compiled object is not ARM64 COFF: {obj}")
    objects.append(obj)
libtool = Path(args.cc).with_name("llvm-lib" + Path(args.cc).suffix)
library = args.out / "SwitchWifiTransport.lib"
subprocess.run([str(libtool), "/nologo", f"/out:{library}", *map(str, objects)], check=True)
print(f"ARM64 KMDF transport library: {library}")
print("This library is not an installable Wi-Fi adapter or a hardware test result.")
