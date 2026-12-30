"""The screen for real states: pages, fonts, sprites and palette as the game
has them while a mission runs, so that functions that draw can be compared by
the pages they draw into.

  python3 tests/native/dos/function_diff.py --screen [name ...]

Both sides run their own driver: the original's in the image, the library's on
the host. A region of each page is compared like any other block."""
import ctypes
import random
import struct

import function_diff_core as core
import function_diff_world as world

PAGE_BYTES = 64000
SCREEN, BACK, SLOT = 0xa0000, 0xb0000, 0x78000     # SLOT: function_diff_real.PAGE
TILES = 0xeb000                 # the map tiles (ICON.ICN): behind the blocks of the real states, and clear
                                # of the overlays at 60000h-77000h
SPRITES = 0x90100               # 65024 bytes to the video memory: the sprite sets
FONTS = (('font8', 'NEW8P.FNT', ('font_default',)), ('font6', 'NEW6P.FNT', ('text_font1',)),
         ('font10', 'NEW10P.FNT', ()), ('font3', 'STD3P.FNT', ()))


def pages(sides):
    """Before scenario_load: finish_load reads the sprite sets into slot 7."""
    for slot, segment in enumerate((SCREEN, SCREEN, BACK, SLOT, BACK, BACK, SLOT, SPRITES, BACK, SLOT)):
        sides.set_int('page_segments', segment >> 4, offset=2 * slot)
        sides.set_int('page_sizes', 0xfa00, 4, offset=4 * slot)


def panel_widgets(sides, blocks):
    """player_ui_list as initialize_widgets (static) builds it from
    widget_descriptors, which panel_draw looks its buttons up in. They have
    no picture, so ui_widget_draw draws nothing of them."""
    rows, at = [], sides.public['widget_descriptors']
    while True:
        row = struct.unpack('<h4s9h', sides.dos_bytes(at + 24 * len(rows), 24))
        if row[0] == -1:
            break
        rows.append(row)
    blocks.add('panel_widgets', sides.pointees[sides.variables['player_ui_list'][1]], len(rows))
    element = next(r for r in sides.regions if r.name == 'panel_widgets').element
    for i, (ident, _click, key, flags, _image, x, y, width, height, text, _unused) in enumerate(rows):
        for field, value in (('id', ident), ('shortcut', key), ('alternate', key), ('flags', flags), ('x', x),
                             ('y', y), ('width', width), ('height', height), ('text', text)):
            sides.put_field('panel_widgets', i, sides.types.field(element, field)[0],
                            struct.pack('<H', value & 0xffff))
        if i + 1 < len(rows):
            sides.set_pointer('panel_widgets', i, 'next', ('region', 'panel_widgets', i + 1))
    sides.point('player_ui_list', 'panel_widgets')


def setup(sides, files, blocks):
    """Behind scenario_load and finish_load."""
    BYTE = world.BYTE
    noise = random.Random('screen').randbytes(PAGE_BYTES)
    for name, at in (('screen', SCREEN), ('back', BACK)):
        sides.add_region(name, BYTE, PAGE_BYTES, at)
        sides.fill(name, noise)
    sides.add_region('sprite_slot', BYTE, 0xfe00, SPRITES)
    # the work area of packed sprites, as initialize_game gives it
    blocks.bytes('sprite_work', bytes(1500))
    sides.point('sprite_scratch_block', 'sprite_work')
    sides.call('sprite_scratch_set', [('region', 'sprite_work', 0), 1500])
    for name, file, pointers in FONTS:
        blocks.bytes(name, files.files[file])
        for pointer in pointers:
            sides.point(pointer, name)
    palette = files.files['IBM.PAL']
    for name in ('graphics_palette', 'palette_active', 'palette_black'):
        if name in sides.variables and name in sides.public:
            blocks.bytes(name, bytes(768) if name == 'palette_black' else palette)
            sides.point(name, name)
    for name in ('remap_house', 'remap_dark', 'remap_light'):
        sides.fill(name, bytes(range(256)))
    panel_widgets(sides, blocks)
    sides.set_int('mouse_disabled', 1, 1)
    sides.set_int('page_selected', 0)
    sides.call('font_bind', [('region', 'font8', 0)])
    sides.call('window_select', [0])
    # the map tiles, where the game has them: slot 5 (initialize_icons, which
    # the real states skip, calls icon_load)
    # (not at SLOT: memory_copy takes a segment of F000h for extended memory)
    assert blocks.host <= TILES and blocks.at <= TILES
    sides.add_region('tile_slot', BYTE, 0xfa00, TILES)
    sides.set_int('page_segments', TILES >> 4, offset=2 * 5)
    # picture_load reads a file through handles the harness does not have; it is
    # stubbed, so what screen_redraw loads is not compared
    sides.plant(files.save_stubs() + [core.Stub('chunk_length', files.chunk_length, raw=True), core.Stub('picture_load')])
    sides.fill('string0', b'ICON.ICN'.ljust(64, b'\0'))
    sides.call('icon_load', [('region', 'string0', 0), 5, 5], limit=300_000_000)
