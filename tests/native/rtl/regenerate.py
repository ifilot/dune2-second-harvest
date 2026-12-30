#!/usr/bin/env python3
"""Compile the test programs of this folder with Borland C++ 3.1 in DOSBox,
run them and write their output to expected/NAME.txt.

  DOS_TOOLCHAIN=... python3 tests/native/rtl/regenerate.py [--check]

--check compares with the committed fixtures and writes nothing.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
NAMES = ['t_fmt', 't_scan', 't_str', 't_file']
CONFIG = ('[sdl]\nfullscreen=false\noutput=surface\n[dosbox]\nmemsize=16\n'
          '[cpu]\ncore=normal\ncputype=386\ncycles=max\n[mixer]\nnosound=true\n')


def borland(out, programs):
    """programs: DOS name -> (source text, bcc options).  Compile each with
    Borland C++ in DOSBox, run it and return its output (CR removed).  The
    files the sources include must be in `out` already."""
    toolchain = Path(os.environ['DOS_TOOLCHAIN']).resolve()
    lines = ['@echo off', r'path C:\BC\BIN', 'D:']
    for name, (source, options) in programs.items():
        (out / (name + '.C')).write_text(source, encoding='latin1')
        lines += [r'bcc %s -IC:\BC\INCLUDE -LC:\BC\LIB %s.C > %s.ERR' % (options, name, name),
                  '%s > %s.OUT' % (name, name)]
    (out / 'RUN.BAT').write_text('\r\n'.join(lines + ['exit', '']), newline='')
    (out / 'dosbox.conf').write_text(CONFIG)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               LD_LIBRARY_PATH=os.environ.get('DOSBOX_LIBRARY_PATH', ''))
    subprocess.run([os.environ.get('DOSBOX', '/usr/bin/dosbox'), '-conf', str(out / 'dosbox.conf'),
                    '-c', 'mount c "%s"' % toolchain, '-c', 'mount d "%s"' % out,
                    '-c', 'D:', '-c', 'RUN.BAT', '-c', 'exit'], env=env,
                   stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT, timeout=300, check=True)
    results = {}
    for name in programs:
        result = out / (name + '.OUT')
        if not result.exists() or not (out / (name + '.EXE')).exists():
            sys.exit('FAIL: %s did not compile or run; see %s' % (name, out / (name + '.ERR')))
        results[name] = result.read_bytes().replace(b'\r', b'')
    return results


def main():
    out = ROOT / 'build/dune2/rtl/borland'
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    shutil.copy(HERE / 'rtltest.h', out / 'RTLTEST.H')
    results = borland(out, {name.upper(): ((HERE / (name + '.c')).read_text(encoding='latin1'), '-ml')
                            for name in NAMES})
    bad = 0
    for name in NAMES:
        data = results[name.upper()]
        fixture = HERE / 'expected' / (name + '.txt')
        if '--check' in sys.argv:
            same = fixture.exists() and fixture.read_bytes() == data
            bad += not same
            print('%s: %d lines, %s' % (name, data.count(b'\n'), 'as committed' if same else 'DIFFERS'))
        else:
            fixture.parent.mkdir(exist_ok=True)
            fixture.write_bytes(data)
            print('%s: %d lines written' % (name, data.count(b'\n')))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
