"""Generate private prototype resources from the local English DOS archives."""
from pathlib import Path
import sys

import dune2_asset_export as formats


def archive(folder, name, digest):
    data = (folder / name).read_bytes()
    if formats.sha(data) != digest:
        raise ValueError(f'{name} does not match the v1.0 prototype input')
    return {key: member for key, _, member in formats.parse_pak(data)}


def extract(folder):
    dune = archive(folder, 'DUNE.PAK', 'aa70446f4bc4f82675bc94a5f2706140c641d9e14afbcf7ad2a16b63746dc5c4')
    intro = archive(folder, 'INTRO.PAK', formats.KNOWN_PAK_SHA256['INTRO.PAK'])
    voc = archive(folder, 'VOC.PAK', '7d1abc99efba007017e163a306a1e11df9a41a4cc45e1c6dfa099d81636575ea')
    yield 'palette', formats.vga_rgb(dune['IBM.PAL'])
    yield 'title', formats.decode_cps(intro['TITLE.CPS'])['pixels']
    yield 'crests', formats.decode_cps(dune['HERALD.CPS'])['pixels']
    yield 'panel', formats.decode_cps(dune['SCREEN.CPS'])['pixels']
    tiles = formats.decode_icn(dune['ICON.ICN'], formats.ICN_HIGH_NIBBLE_FIRST)['tiles']
    landscape = formats.decode_icon_map(dune['ICON.MAP'])[9]
    yield 'terrain', b''.join(tiles[i] for i in landscape)
    # sprite_files_load places UNITS2 immediately after the first 110 entries.
    sprites = formats.decode_shp(dune['UNITS2.SHP'])
    for name, start in [('body', 0), ('weapon', 30)]:
        yield name, b''.join(s['pixels'] for s in sprites[start:start + 5])
    font = formats.decode_fnt(dune['NEW8P.FNT'])
    for ch in range(32, 127):
        glyph = font['glyphs'][ch]
        if glyph['width'] > 12 or font['height'] != 11:
            raise ValueError('unexpected font geometry')
    yield 'widths', bytes(g['width'] for g in font['glyphs'][32:127])
    yield 'letters', b''.join(g['pixels'].ljust(12 * 11, b'\0') for g in font['glyphs'][32:127])
    button = formats.decode_voc(voc['BUTTON.VOC'])
    yield 'button', button['samples']
    yield 'button_rate', button['rate']


def generate(folder, output):
    resources = list(extract(folder))
    with output.open('w', encoding='ascii') as stream:
        print('#include "assets.h"', file=stream)
        for name, data in resources:
            if isinstance(data, int):
                print(f'const int {name} = {data};', file=stream)
                continue
            print(f'const uint8_t {name}[] = {{', file=stream)
            for i in range(0, len(data), 32):
                print(','.join(map(str, data[i:i+32])) + ',', file=stream)
            print('};', file=stream)
            print(f'_Static_assert(sizeof {name} == {len(data)}, "{name} size");', file=stream)


if __name__ == '__main__':
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
