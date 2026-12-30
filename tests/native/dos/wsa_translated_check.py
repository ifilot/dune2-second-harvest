#!/usr/bin/env python3
"""The translator's wsa.c (with adaptations.json) against the original's wsa
routines, on the animations of the game: wsa_inline_check.check_animation,
with this build in place of the stand-in.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/wsa_translated_check.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from save_translation import compile_translated, translate  # noqa: E402
import wsa_inline_check as wsa  # noqa: E402

HERE, NATIVE = wsa.HERE, wsa.NATIVE


def build(tree, directory, name, *defines):
    directory = Path(directory)
    obj = compile_translated(tree, 'scenes/wsa.c', directory / (name + '.o'))
    out = directory / (name + '.so')
    errno = directory / 'errno.c'               # of rtl_string.c's strtol
    errno.write_text('#include <stdint.h>\nint16_t dos_errno;\n')
    others = [wsa.HELPERS, HERE / 'wsa_stubs.c'] + [NATIVE / p for p in (
        'scenes/delta.c', 'scenes/wsaframe.c', 'engine/memory/memxfer.c',
        'engine/memory/farptr.c', 'engine/files/decode.c', 'rtl/rtl_string.c')]
    subprocess.run(['gcc', '-shared', '-fPIC', '-std=c17', '-fsigned-char', '-fno-strict-aliasing',
                    '-fwrapv', '-O1', '-I', str(NATIVE), '-I', str(NATIVE / 'rtl'), *defines,
                    '-Wl,-z,defs', str(obj), str(errno), *map(str, others), '-o', str(out)], check=True)
    return out


def main():
    failed = False
    tree = translate()
    with tempfile.TemporaryDirectory() as directory:
        try:
            files, stats = wsa.check_animation(build(tree, directory, 'wsa'))
            print('animation (translated wsa.c): %d files; %s; identical'
                  % (files, ', '.join('%s %d' % item for item in stats.items())))
        except wsa.Differs as error:
            failed = True
            print('animation: FAILED: %s' % error)
        try:
            wsa.check_animation(build(tree, directory, 'broken', '-DWSA_BREAK'), 40)
            failed = True
            print('rejection: -DWSA_BREAK NOT rejected')
        except wsa.Differs:
            print('rejection: the helper -DWSA_BREAK rejected')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
