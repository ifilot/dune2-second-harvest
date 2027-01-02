"""The maps of Enhanced (src/native/maps/*.map) as a table in C, for app/maps.c.

A map is a text: lines "name ...", "about ..." and four of "start COLUMN ROW" around
the middle, an empty line, and then a row of letters for each row of tiles:
  .  sand    ~  dunes    #  rock    ^  mountain    :  spice    %  thick spice
It is a square whose side is a multiple of 4."""
import argparse
from pathlib import Path

LETTERS = '.~#^:%'  # in the order of Land, app/maps.h


def read(path):
    head, _, body = path.read_text(encoding='ascii').partition('\n\n')
    lines = [line.split(' ', 1) for line in head.splitlines()]
    values = {key: value for key, value in lines if key != 'start'}
    starts = [tuple(map(int, value.split())) for key, value in lines if key == 'start']
    rows = body.splitlines()
    side = len(rows)
    if side % 4 or not 32 <= side <= 256 or any(len(row) != side or set(row) - set(LETTERS) for row in rows):
        raise SystemExit('%s: not a square of 32 to 256 rows, or another letter than %s' % (path, LETTERS))
    if len(starts) != 4 or any(not 0 <= at < side for start in starts for at in start):
        raise SystemExit('%s: it needs four places to start' % path)
    if not 0 < len(values['name']) <= 20 or not 0 < len(values['about']) <= 88:
        raise SystemExit('%s: the name has room for 20 letters, and what is said about it for 88' % path)
    return values, starts, [LETTERS.index(letter) for row in rows for letter in row]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('output', type=Path)
    parser.add_argument('maps', type=Path, nargs='+')
    options = parser.parse_args()
    lands, table = [], []
    for path in options.maps:
        values, starts, tiles = read(path)
        name = 'land_' + path.stem.replace('-', '_')
        # Two tiles in a byte.
        packed = [low | high << 4 for low, high in zip(tiles[::2], tiles[1::2])]
        lands.append('static const uint8_t %s[] = {%s};\n' % (name, ','.join(map(str, packed))))
        side = int(len(tiles) ** .5)
        table.append('    {"%s", "%s", "%s", %d, {%s}, %s},\n' % (
            path.stem, values['name'], values['about'], side, ', '.join(str(y * side + x) for x, y in starts), name))
    options.output.write_text(''.join(lands) + 'const MapInfo maps[] = {\n' + ''.join(table) + '};\n', encoding='ascii')


if __name__ == '__main__':
    main()
