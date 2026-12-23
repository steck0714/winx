#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${EDK2_ROOT:?Set EDK2_ROOT to the pinned EDK II checkout}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for profile in ICOSA IOWA HOAG AULA GENERIC QEMU; do
    case "$profile" in
        ICOSA)   set -- -DSWITCH_BOARD_ICOSA -DEXPECTED_BOARD=WinxSwitchBoardIcosa ;;
        IOWA)    set -- -DSWITCH_BOARD_IOWA -DEXPECTED_BOARD=WinxSwitchBoardIowa ;;
        HOAG)    set -- -DSWITCH_BOARD_HOAG -DEXPECTED_BOARD=WinxSwitchBoardHoag ;;
        AULA)    set -- -DSWITCH_BOARD_AULA -DEXPECTED_BOARD=WinxSwitchBoardAula ;;
        GENERIC) set -- -DEXPECTED_BOARD=WinxSwitchBoardUnknown ;;
        QEMU)    set -- -DSWITCH_QEMU_TEST -DEXPECTED_BOARD=WinxSwitchBoardUnknown ;;
    esac
    cc -std=c11 -Wall -Wextra -Werror -fshort-wchar -I"$EDK2_ROOT/MdePkg/Include" \
       -I"$EDK2_ROOT/MdePkg/Include/AArch64" "$@" test.c -o "$tmp/test"
    "$tmp/test"
    case "$profile" in
        ICOSA) set -- "$@" -DSWITCH_ERISTA_GPU ;;
        IOWA)  set -- "$@" -DSWITCH_IOWA_GPU ;;
        HOAG)  set -- "$@" -DSWITCH_LITE_GPU ;;
        AULA)  set -- "$@" -DSWITCH_OLED_GPU ;;
        *)     continue ;;
    esac
    cc -std=c11 -Wall -Wextra -Werror -fshort-wchar -I"$EDK2_ROOT/MdePkg/Include" \
       -I"$EDK2_ROOT/MdePkg/Include/AArch64" -I../../../Include "$@" test_handoff.c \
       ../../../Library/PlatformBootManagerLib/GpuHandoff.c \
       ../../../Drivers/GpuHandoffApp/GpuHandoffApp.c -o "$tmp/handoff"
    "$tmp/handoff"
done
