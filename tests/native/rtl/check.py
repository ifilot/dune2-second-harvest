#!/usr/bin/env python3
"""Compare the host library src/native/dos/rtl with Borland's.

  python3 tests/native/rtl/check.py

Compiles the test programs for the host, runs each in an empty folder and
compares the output with expected/NAME.txt, which is Borland's
(regenerate.py).  Then builds the library with deliberate faults (-DRTL_FAULT_*)
and requires the comparison to reject each.  Also checks the _ctype bytes
against DUNE2.EXE and dosdrive.c.
"""
import difflib
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RTL = ROOT / 'src/native/dos/rtl'
OUT = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/rtl/host'))
NAMES = ['t_fmt', 't_scan', 't_str', 't_file']
FAULTS = {'FORMAT': 't_fmt', 'SCAN': 't_scan', 'ATOL': 't_scan', 'QSORT': 't_str', 'RAND': 't_str',
          'FILE': 't_file'}
CC = os.environ.get('CC', 'gcc')
FLAGS = ['-std=c17', '-D_DEFAULT_SOURCE', '-fsigned-char', '-O1', '-g', '-Wall', '-Wextra']


def build(name, out, defines=()):
    sources = sorted(str(p) for p in RTL.glob('*.c'))
    test = [str(HERE / (name + '.c'))]
    exe = out / name
    # the test programs are C90 for Borland; their warnings are not of interest
    objects = []
    for source in sources + test:
        obj = out / (Path(source).stem + '.o')
        flags = FLAGS if source in sources else ['-std=c17', '-fsigned-char', '-O1', '-w']
        subprocess.run([CC, *flags, *defines, '-I', str(RTL), '-I', str(HERE), '-c', source, '-o', str(obj)],
                       check=True)
        objects.append(str(obj))
    subprocess.run([CC, *objects, '-o', str(exe)], check=True)
    return exe


def run(name, defines=(), tag=''):
    out = OUT / (tag or 'ok')
    out.mkdir(parents=True, exist_ok=True)
    exe = build(name, out, defines)
    work = out / (name + '.dir')
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir()
    done = subprocess.run([str(exe)], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60)
    got = done.stdout.replace(b'\r', b'').decode('latin1').splitlines()
    want = (HERE / 'expected' / (name + '.txt')).read_bytes().decode('latin1').splitlines()
    return done.returncode, got, want


def ctype_check():
    exe = Path(os.environ.get('DUNE2_REFERENCE', ROOT / 'binaries/game-v1.0/DUNE2.EXE'))
    data = exe.read_bytes()
    at = struct.unpack_from('<H', data, 8)[0] * 16 + 0x332F0 + 0x6DCC - 128
    text = (RTL / 'rtl_ctype.inc').read_text()
    have = bytes(int(x, 16) for x in text.replace('\n', '').split(',') if x.strip())
    return have == data[at:at + 385]


def drive_check():
    harness = OUT / 'drive.c'
    harness.write_text('#include <stdio.h>\n#include <stdint.h>\n'
                       'char file_current_drive, file_highest_drive;\n'
                       'void drive_initialize(void); int16_t drive_is_active(int16_t);\n'
                       'int main(void){ int d; drive_initialize();\n'
                       ' printf("%d %d", file_current_drive, file_highest_drive);\n'
                       ' for (d = -1; d < 6; d++) printf(" %d", drive_is_active((int16_t)d));\n'
                       ' return 0; }\n')
    exe = OUT / 'drive'
    subprocess.run([CC, *FLAGS, str(harness), str(ROOT / 'src/native/dos/engine/files/dosdrive.c'),
                    *sorted(str(p) for p in RTL.glob('*.c')), '-o', str(exe)], check=True)
    return subprocess.run([str(exe)], stdout=subprocess.PIPE, check=True).stdout.decode() == '2 2 0 0 0 1 0 0 0'


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    bad = 0
    for name in NAMES:
        status, got, want = run(name)
        same = status == 0 and got == want
        bad += not same
        differ = sum(a != b for a, b in zip(got, want)) + abs(len(got) - len(want))
        print('%-7s %5d lines of Borland output, %d differ%s' %
              (name, len(want), differ, '' if same else ' FAIL (exit %d)' % status))
        if not same:
            for line in list(difflib.unified_diff(want, got, 'borland', 'host', lineterm='', n=0))[:30]:
                print('  ' + line[:200])
    for fault, name in FAULTS.items():
        status, got, want = run(name, ['-DRTL_FAULT_' + fault], 'fault_' + fault.lower())
        rejected = status != 0 or got != want
        bad += not rejected
        print('fault %-6s in %s: %s' % (fault, name, 'rejected' if rejected else 'NOT DETECTED, FAIL'))
    for label, ok in (('_ctype bytes against DUNE2.EXE', ctype_check()), ('dosdrive.c', drive_check())):
        bad += not ok
        print('%s: %s' % (label, 'ok' if ok else 'FAIL'))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
