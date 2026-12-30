"""The letter pairs of the game's packed texts, for src/native/assets/decode.c.

  python3 tools/dune2_native_tables.py OUT-FOLDER

Writes text_tables.inc. Everything else that Enhanced needs of the game is read
from the player's files when it runs."""
from pathlib import Path
import sys

from dune2_text_table import FIRST, SECOND


def main():
    (Path(sys.argv[1]) / 'text_tables.inc').write_text(''.join(
        'static const uint8_t %s[%d] = {%s};\n' % (name, len(data), ','.join(map(str, data)))
        for name, data in (('text_first', FIRST), ('text_second', SECOND))))


if __name__ == '__main__':
    main()
