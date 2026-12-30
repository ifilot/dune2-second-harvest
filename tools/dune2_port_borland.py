"""Compile and run C programs with Borland C++ 3.1 under DOSBox.

For the differential test of the lowering translator
(tests/native/lower): each program is compiled with bcc in the large
model, as the game is, linked with Borland's library, run, and its
standard output is kept as NAME.OUT. The mechanism is that of
tools/dune2_link_build.py: a batch file in a directory mounted as D:,
the toolchain mounted as C:, no window, no sound.

    python3 tools/dune2_port_borland.py --out build/port/borland A.C B.C
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

CONFIG = ('[sdl]\nfullscreen=false\noutput=surface\n[dosbox]\nmemsize=16\n'
          '[cpu]\ncore=normal\ncputype=386\ncycles=fixed %d\n[mixer]\nnosound=true\n')

# The options of the game's files that matter to what a program computes:
# the large model. -y, -d, -i64 and the segment names do not.
OPTIONS = '-ml'


def run(sources, out, options=OPTIONS, cycles=200000, timeout=600, toolchain=None,
        dosbox=None, library_path=None):
    """Compiles and runs each source (a path; the DOS name is its upper-case
    file name, at most 8.3). Returns {name: output text or None}; the
    compiler's messages are in NAME.TXT."""
    toolchain = Path(toolchain or os.environ.get('DOS_TOOLCHAIN', '../msdos-kakuro/buildenv'))
    dosbox = dosbox or os.environ.get('DOSBOX', '/usr/bin/dosbox')
    library_path = library_path or os.environ.get('DOSBOX_LIBRARY_PATH', '/usr/lib/x86_64-linux-gnu')
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    lines = ['@echo off', r'path C:\BC\BIN', 'D:']
    names = []
    for source in sources:
        source = Path(source)
        dos_name = source.name.upper()
        stem = dos_name.rsplit('.', 1)[0]
        if len(stem) > 8:
            raise SystemExit('%s: no 8.3 name' % source)
        target = out / dos_name
        if source.resolve() != target:
            shutil.copyfile(source, target)
        for old in (stem + '.EXE', stem + '.OUT', stem + '.TXT', stem + '.OBJ'):
            if (out / old).exists():
                (out / old).unlink()
        lines.append(r'bcc %s -IC:\BC\INCLUDE -LC:\BC\LIB %s > %s.TXT' % (options, dos_name, stem))
        lines.append('if exist %s.EXE %s.EXE > %s.OUT' % (stem, stem, stem))
        names.append(stem)
    (out / 'RUN.BAT').write_text('\r\n'.join(lines + ['exit', '']), newline='')
    (out / 'dosbox.conf').write_text(CONFIG % cycles)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', LD_LIBRARY_PATH=library_path)
    done = subprocess.run([dosbox, '-conf', str(out / 'dosbox.conf'), '-c', 'mount c "%s"' % toolchain.resolve(),
                           '-c', 'mount d "%s"' % out, '-c', 'D:', '-c', 'RUN.BAT', '-c', 'exit'], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    (out / 'RUN.LOG').write_bytes(done.stdout)
    results = {}
    for stem in names:
        path = out / (stem + '.OUT')
        results[stem] = path.read_bytes().decode('latin-1').replace('\r\n', '\n') if path.exists() else None
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--options', default=OPTIONS)
    parser.add_argument('--cycles', type=int, default=200000)
    args = parser.parse_args()
    results = run(args.sources, args.out, args.options, args.cycles)
    status = 0
    for name, text in results.items():
        if text is None:
            status = 1
            print('%s: no output; compiler said:' % name)
            print((args.out / (name + '.TXT')).read_bytes().decode('latin-1'))
        else:
            print('%s: %d lines' % (name, text.count('\n')))
    return status


if __name__ == '__main__':
    sys.exit(main())
