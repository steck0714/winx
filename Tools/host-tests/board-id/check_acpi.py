#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Compare built Switch DSDTs and execute Aula's presence check in ACPICA."""

import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile


GPU = r"\_SB.GPU0"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def evaluate(table, names, init=None):
    raw = table.read_bytes()
    require(raw[:4] == b"DSDT" and len(raw) >= 36 and
            int.from_bytes(raw[4:8], "little") == len(raw) and sum(raw) % 256 == 0,
            f"Invalid DSDT header or checksum: {table}")
    args = ["acpiexec", "-di", "-dt"]
    if init:
        args.extend(["-fi", str(init)])
    commands = ";".join(f"evaluate {GPU}.{name}" for name in names)
    proc = subprocess.run([*args, "-b", commands, str(table)], check=True, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
    require("successfully acquired and loaded" in proc.stdout, f"Failed to load {table}")
    parts = re.split(r"(?m)^Evaluating " + re.escape(GPU) + r"\.(\w+)\s*$", proc.stdout)
    sections = dict(zip(parts[1::2], parts[2::2]))
    require(set(sections) == set(names), f"Incomplete ACPICA evaluation: {table}")
    return sections


def integers(output):
    return [int(v, 16) for v in re.findall(r"\[Integer\] = ([0-9A-Fa-f]+)", output)]


def gpu_resources(table):
    sections = evaluate(table, ["_HID", "_UID", "_CLS", "_CRS"])
    require(re.search(r'\[String\] Length 08 = "SWOA0F01"', sections["_HID"]) and
            integers(sections["_UID"]) == [0] and integers(sections["_CLS"]) == [3, 2, 0],
            f"Unexpected GPU identification: {table}")
    buf = sections["_CRS"]
    match = re.search(r"\[Buffer\] Length ([0-9A-Fa-f]+)", buf)
    require(match, f"Missing resource buffer: {table}")
    rows = re.findall(r"(?m)^\s*[0-9A-Fa-f]+:\s*((?:[0-9A-Fa-f]{2}[ \t]+)+)//", buf)
    data = bytes.fromhex(" ".join(rows))
    require(len(data) == int(match[1], 16), f"Incomplete buffer: {table}")
    return data


def check_aula_status(table, directory):
    tests = [
        (0x2120, 0x40000, 15), (0x12121, 0x404f8, 15),
        (0x2110, 0x40000, 0), (0x2110, 4, 0),
        (0x2120, 0x10000, 0), (0x2121, 0x20000, 0),
        (0x2120, 0x40100, 0), (0x2120, 0x40004, 0),
        (0x2120, 0, 0), (0xffffffff, 0xffffffff, 0),
    ]
    init = directory / "fields.txt"
    for hidrev, odm4, expected in tests:
        init.write_text(f"{GPU}.HREV {hidrev:#x}\n{GPU}.ODM4 {odm4:#x}\n")
        sections = evaluate(table, ["HREV", "ODM4", "_STA"], init)
        got = [integers(sections[name]) for name in ("HREV", "ODM4", "_STA")]
        require(got == [[hidrev], [odm4], [expected]], f"Unexpected _STA: {got}")
    print(f"Aula _STA passed {len(tests)} simulated register pairs")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("aula", "aula-reference", "aula-disabled", "icosa", "iowa", "hoag", "hoag-base"):
        parser.add_argument("--" + flag, type=Path, required=True)
    args = parser.parse_args()
    for board in (args.iowa, args.aula_disabled):
        section = evaluate(board, ["_HID"])["_HID"]
        require(f"Evaluation of {GPU}._HID failed with status AE_NOT_FOUND" in section,
                f"Unexpected GPU0 or evaluation error: {board}")
    resources = gpu_resources(args.aula)
    require(resources == gpu_resources(args.aula_reference),
            "Aula GPU0 differs from the provided board reference")
    def irq(gsi):
        return struct.pack("<BHBBI", 0x89, 6, 1, 1, gsi)

    tail = b"".join(irq(gsi) for gsi in (189, 190, 105)) + b"\x79\x00"
    require(len(resources) == 14 * 12 + len(tail) and resources.endswith(tail),
            "Unexpected Aula memory or interrupt layout")
    for index in range(14):
        require(resources[12*index:12*index+3] == b"\x86\x09\x00",
                "Expected Memory32Fixed descriptors")
    print(f"Aula GPU0 matches the reference; _CRS sha256 {hashlib.sha256(resources).hexdigest()}")
    with tempfile.TemporaryDirectory() as temp:
        check_aula_status(args.aula, Path(temp))
    require(args.hoag.read_bytes() == args.hoag_base.read_bytes(),
            "Lite DSDT differs from its same-options reference build")
    expected = resources[:12*12] + irq(189) + irq(190) + b"\x79\x00"
    require(gpu_resources(args.hoag) == expected, "Unexpected Lite GPU0 resources")
    spare = struct.pack("<BH BII", 0x86, 9, 0, 0x7000fb88, 12)
    require(gpu_resources(args.icosa) == resources[:12*12] + spare + irq(189) + irq(190) + b"\x79\x00",
            "Icosa render resources or speedo revision window differ")
    with tempfile.TemporaryDirectory() as temp:
        init = Path(temp) / "icosa-fields.txt"
        for hidrev, odm4, expected in [(0x2110,4,15),(0x12111,0xf8,0),(0x2110,0xfc,15),
                (0x2120,4,0),(0x2110,0x10004,0),(0x2110,0x104,0),(0x2110,0,0)]:
            init.write_text(f"{GPU}.HREV {hidrev:#x}\n{GPU}.ODM4 {odm4:#x}\n")
            require(integers(evaluate(args.icosa,["_STA"],init)["_STA"]) == [expected],
                    "Icosa presence check differs")
    print("Icosa render/calibration resources and identity; unchanged Lite DSDT passed")


if __name__ == "__main__":
    main()
