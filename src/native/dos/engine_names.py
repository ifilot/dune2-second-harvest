#!/usr/bin/env python3
"""The header that keeps the names of an engine to itself (engines.cmake).

  engine_names.py NM PREFIX LIST-OF-OBJECTS HEADER

Writes a line "#define name PREFIXname" for each external name that the
objects define."""
import re
import subprocess
import sys
from pathlib import Path


def defined(nm, objects):
    names = set()
    for i in range(0, len(objects), 100):       # the command line of Windows is short
        text = subprocess.run([nm, '-g', '--defined-only', '-P', *objects[i:i + 100]],
                              capture_output=True, text=True, check=True).stdout
        names |= {line.split()[0] for line in text.splitlines() if len(line.split()) > 2}
    # What the compiler makes itself follows the names it is made from.
    return {name for name in names if re.fullmatch(r'\w+', name) and not name.startswith('__')}


def main():
    nm, prefix, listed, header = sys.argv[1:]
    names = defined(nm, [line for line in Path(listed).read_text().splitlines() if line])
    if 'host_play' not in names or 'dune2_main' not in names:
        sys.exit('engine_names.py: the objects are not those of an engine')
    Path(header).write_text(''.join('#define %s %s%s\n' % (name, prefix, name) for name in sorted(names)))
    print('%d names' % len(names))


if __name__ == '__main__':
    main()
