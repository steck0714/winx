#!/usr/bin/env python3
"""Host fault controls over verbatim Windows driver lifecycle functions.

Only the KMDF/ACPI/GpioClx/UART/VHF boundary is simulated; this is not a
Windows-kernel or physical-input receipt. Compile the real ARM64 SYS too.
"""
from pathlib import Path
import argparse, hashlib, json, re, subprocess, tempfile

here = Path(__file__).resolve().parent
driver = here.parent / 'switchjoycon.c'
source = driver.read_text()

def function(name):
    match = re.search(r'^static [A-Z][A-Z_ ]*\b' + name + r'\([^;]*?\)\s*\{', source, re.M)
    assert match, name
    start = source.index('{', match.start())
    depth = 1
    end = start + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[match.start():end]

names = ['GpioIo', 'ReadReg', 'WriteReg', 'NowMs', 'Submit', 'Receive', 'Enable', 'Disable',
         'Quiesce', 'UartInit', 'Online', 'Retry', 'Detect', 'Transmit', 'Pump',
         'RailPowerOff', 'EnterD0', 'Start', 'SleepRail', 'Stop', 'ExitD0', 'Release', 'Prepare']
types = source[source.index('enum { Data='):source.index('static UCHAR InputDescriptor')]
template = (here / 'lifecycle.c.in').read_text()
text = template.replace('@TYPES@', types).replace('@FUNCTIONS@', '\n\n'.join(map(function, names)))
parser = argparse.ArgumentParser()
parser.add_argument('--out', type=Path)
args = parser.parse_args()
with tempfile.TemporaryDirectory() as temp:
    out = args.out or Path(temp)
    out.mkdir(parents=True, exist_ok=True)
    code = out / 'lifecycle.c'
    code.write_text(text)
    commands = [['clang', '-std=c11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                 '-fsanitize=address,undefined', '-I' + str(here.parent), str(code), '-o', str(out/'test')],
                [str(out/'test')]]
    receipt = {'physical': False, 'windows_kernel': False, 'functions': names,
               'source_sha256': hashlib.sha256(driver.read_bytes()).hexdigest(), 'commands': []}
    for i, command in enumerate(commands):
        r = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        (out/f'{i}.log').write_text(r.stdout)
        print(r.stdout, end='', flush=True)
        receipt['commands'].append({'command': command, 'exit': r.returncode,
            'log_sha256': hashlib.sha256(r.stdout.encode()).hexdigest()})
        (out/'receipt.json').write_text(json.dumps(receipt, indent=2)+'\n')
        if r.returncode: raise SystemExit(r.returncode)
