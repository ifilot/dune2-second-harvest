"""The window of a factory or a starport as a state for function_diff_flow.py.

A row of its table with the token ^window starts from an open window, one with
^closed from the moment in front of purchase_setup. The windows are made once,
in front of the processes that run the rows, by the game's own purchase_setup
and purchase_next on both sides; a window that does not come out alike on the
two sides is an error. Other tokens of such a row:

  &button:NAME      the widget of the window that NAME is the click routine
                    of; only windows that have one are drawn from
  window.FIELD      the number FIELD of the window (panel, starport, upgrade)

CASES cases of a row are every window with every line that shows as the selected
one. In front of a case of a starport the quantities ordered, their sum and the
credits are drawn, as plus and minus could have left them.

Slot 5 holds the widgets, the table for gray items and the picture, one behind
the other. A widget is larger on the host, so what is behind them lies
elsewhere there. The slot is therefore compared as three blocks, each with its
own place on the two sides, and two numbers that follow from the size of a
widget are compared as such: purchase_capacity by what it is less, the result
of purchase_build in widgets. Of the picture only the eight bytes of the two
pointers in its header are left out (Sides._without_header says why), and what
stands behind the end of the file name in it."""
import ctypes
import random
import struct

import function_diff_screen as screen
import function_diff_world as world

SLOT = screen.TILES
SLOT_BYTES = 0xfa00
TEXTS = SLOT + 0x10000          # DUNE.ENG, behind the slot: the texts with their formats
MOVIE_BYTES = 40000             # the largest picture of an item takes 17000 bytes
BUTTONS = 13                    # BUTTON_COUNT of factory.c
FIRST_WIDGET = 46
VISIBLE = 4
OPEN = -1                       # PURCHASE_OPEN
CREDITS = 1500

# (name, screen state, panel, starport, price of an upgrade, {type: available},
# clicks on the arrow down). -1 is an item shown gray. The states are those of
# function_diff_real.STATES: each has another house.
UNITS, STRUCTURES = 0, 1
FACTORY = {9: 1, 10: -1, 16: 1}
YARD = {0: 1, 1: -1, 2: 1, 3: 1, 7: 1, 9: 1, 12: -1, 14: 1, 18: 1}
PORT = {0: 4, 2: 1, 4: 9, 5: 2, 7: -1, 9: 7, 11: 1, 13: 3, 15: 2, 16: 1}
WINDOWS = (
    ('factory', 0, UNITS, 0, 300, FACTORY, 0),
    ('repair first', 1, UNITS, 0, 0, FACTORY, 1),
    ('yard', 1, STRUCTURES, 0, 200, YARD, 1),
    ('yard, end', 2, STRUCTURES, 0, 0, YARD, 9),
    ('starport', 0, UNITS, 1, 0, PORT, 0),
    ('starport, scrolled', 1, UNITS, 1, 0, PORT, 6),
    ('starport, end', 2, UNITS, 1, 0, PORT, 10),
)
LEFT_OUT = ('purchase_capacity',)       # compared by capacity()
CASES = len(WINDOWS) * VISIBLE
# keys that the window knows: 1 to 4, + and -, the arrows
KEYS = (2, 3, 4, 5, 13, 12, 96, 98)


class Window:
    def __init__(self, name, state, panel, starport, upgrade, offered, down):
        self.name, self.state, self.offered, self.down = name, state, offered, down
        self.panel, self.starport, self.upgrade = panel, starport, upgrade
        self.closed = self.open = None


def element(sides):
    return sides.pointees[sides.variables['purchase_widgets'][1]]


def sizes(sides):
    """The bytes of a widget on the two sides."""
    return sides.types.dos_size(element(sides)), sides.types.host_size(element(sides))


def blocks(sides, count):
    """The three parts of slot 5 behind `count` widgets."""
    dos, host = (SLOT + count * size for size in sizes(sides))
    sides.regions = [r for r in sides.regions if r.name != 'tile_slot']
    sides.add_region('window_widgets', element(sides), count, SLOT)
    sides.add_region('window_gray', world.BYTE, 256, dos, host)
    sides.add_region('window_movie', world.BYTE, MOVIE_BYTES, dos + 256, host + 256)


def field(sides, table, row, name, value):
    """An integer field of a row of a type table, on both sides."""
    kind = sides.variables[table][2]
    at, t = sides.types.field(kind, name)
    host = next(h for h, d, _, _ in sides.types.leaves(kind) if d == at)
    size = sides.types.dos_size(t)
    data = (value & (1 << 8 * size) - 1).to_bytes(size, 'little')
    sides.m.uc.mem_write(sides.public[table] + row * sides.types.dos_size(kind) + at, data)
    ctypes.memmove(sides.base + sides.symbols[table][0] + row * sides.types.host_size(kind) + host, data, size)


def alike(sides, window, what):
    differences = [d for d in sides.differences()[0] if not d[0].startswith('purchase_capacity')]
    if differences or sides.calls[0] != sides.calls[1]:
        raise RuntimeError('the window "%s" does not come out alike, %s: %r' % (
            window.name, what, differences[:3] or 'calls'))


def buttons(sides):
    """[(element, record as bytes, its click routine)] of the open window."""
    region = next(r for r in sides.regions if r.name == 'window_widgets')
    click = sides.types.field(region.element, 'click')[0]
    out = []
    for i in range(region.count):
        data = bytes(sides.get('window_widgets', i))
        target = sides.dos_target(*struct.unpack_from('<HH', data, click))
        out.append((i, data, target[1] if target and target[0] == 'func' else None))
    return out


def make(sides, states, limit):
    """sides.windows: the windows, closed and open."""
    sides.windows = []
    script = sides.script
    kind = element(sides)
    at = {name: sides.types.field(kind, name)[0] for name in ('id', 'flags', 'x', 'y', 'width', 'height')}
    texts = sides.flow_files.files['DUNE.ENG']
    for row in WINDOWS:
        window = Window(*row)
        sides.restore(states[window.state])
        script.begin('window ' + window.name)
        sides.add_region('window_text', world.BYTE, len(texts), TEXTS)
        sides.fill('window_text', texts)
        sides.point('text_resource', 'window_text')
        # as many widgets as purchase_build will make: the items, two arrows
        # and the cancel button; build and upgrade, or send, +, - and invoice
        blocks(sides, VISIBLE + 3 + (4 if window.starport else 1 + bool(window.upgrade)))
        noise = random.Random('slot').randbytes(MOVIE_BYTES)
        sides.fill('window_gray', noise[:256])
        sides.fill('window_movie', noise)
        for i in range(next(r for r in sides.regions if r.name == 'window_widgets').count):
            sides.put('window_widgets', i, bytes(sizes(sides)[0]))
        for table, panel in (('unit_types', UNITS), ('structure_types', STRUCTURES)):
            for i in range(sides.variables[table][1]):
                field(sides, table, i, 'available', window.offered.get(i, 0) if panel == window.panel else 0)
        for name, value in (('factory_structures', window.panel), ('purchase_starport', window.starport),
                            ('purchase_price', window.upgrade), ('purchase_total', 0), ('purchase_result', OPEN)):
            sides.set_int(name, value)
        player = int.from_bytes(sides.dos_bytes(sides.public['player_house'], 2), 'little')
        sides.point('player_house_record', 'house_pool', player)
        credits_at = sides.types.field(next(r for r in sides.regions if r.name == 'house_pool').element, 'credits')[0]
        sides.put_field('house_pool', player, credits_at, struct.pack('<H', CREDITS))
        sides.call('page_select', [0], limit=limit)
        window.player, window.credits_at = player, credits_at
        window.closed = sides.save()

        sides.calls = [[], []]
        sides.mark()
        sides.call('purchase_setup', [], limit=limit)
        sides.call('purchase_highlight', [1], limit=limit)
        alike(sides, window, 'opened')
        node = next(i for i, _, click in buttons(sides) if click == 'purchase_next')
        for _ in range(window.down):
            sides.call('purchase_next', [('region', 'window_widgets', node)], limit=limit)
        alike(sides, window, 'behind the arrow')
        window.open = sides.save()
        window.count = int.from_bytes(sides.dos_bytes(sides.public['purchase_count'], 2), 'little')
        window.buttons = buttons(sides)
        window.places = []
        for i, data, _ in window.buttons:
            _, flags, x, y, width, height = (int.from_bytes(data[at[n]:at[n] + 2], 'little')
                                             for n in ('id', 'flags', 'x', 'y', 'width', 'height'))
            window.places.append((x + width // 2, y + height // 2))
        sides.windows.append(window)


def orders(sides, window, rng):
    """Quantities, their sum and the credits as plus and minus leave them."""
    kind = sides.variables['factory_orders'][2]
    size, host_size = sides.types.dos_size(kind), sides.types.host_size(kind)
    # in front of the only pointer of the record, so at one offset on both sides
    quantity, price, unit = (sides.types.field(kind, name)[0] for name in ('quantity', 'price', 'type'))
    credits, total = rng.choice((0, 300, CREDITS, CREDITS, 9000)), 0
    for i in range(window.count):
        data = sides.dos_bytes(sides.public['factory_orders'] + i * size, size)
        offered = window.offered[int.from_bytes(data[unit:unit + 2], 'little')]
        wanted = rng.choice((0, 0, 1, offered, rng.randrange(max(offered, 1) + 1)))
        cost = int.from_bytes(data[price:price + 2], 'little')
        wanted = max(0, min(wanted, offered, credits // max(cost, 1)))
        credits -= wanted * cost
        total += wanted
        sides.m.uc.mem_write(sides.public['factory_orders'] + i * size + quantity, bytes([wanted]))
        ctypes.memmove(sides.base + sides.symbols['factory_orders'][0] + i * host_size + quantity,
                       bytes([wanted]), 1)
    sides.set_int('purchase_total', total)
    sides.put_field('house_pool', window.player, window.credits_at, struct.pack('<H', credits))


def begin(sides, tokens, seed):
    """The window of a case is made the state the case starts from. Returns
    the window and the row's tokens for diff.trial."""
    rng = random.Random('window ' + seed)
    wanted = [t.split(':', 1)[1] for t in tokens if t.startswith('&button:')]
    fits = [w for w in sides.windows if all(any(click == name for _, _, click in w.buttons) for name in wanted)]
    # the cases of a row go through the windows in turn, and with each round to the next line
    case = int(seed.rsplit('/', 1)[1])
    window = fits[case % len(fits)]
    opened = '^window' in tokens
    sides.left_out = LEFT_OUT + sides.left_out_always
    sides.restore(window.open if opened else window.closed)
    if '^bare' in tokens:       # purchase_build alone: it clears the room of all thirteen widgets
        sides.add_region('window_widgets', element(sides), BUTTONS, SLOT)
        sides.regions = [r for r in sides.regions if r.name not in ('window_gray', 'window_movie')]
        sides.point('purchase_workspace', 'window_widgets')
        for i in range(BUTTONS):
            sides.put('window_widgets', i, bytes(sizes(sides)[0]))
    if '^dirty' in tokens:      # the table is there already: loading it again would show nothing
        sides.fill('window_gray', random.Random(seed).randbytes(256))
    if opened:
        sides.set_int('purchase_selection', case // len(fits) % min(window.count, VISIBLE))
        if window.starport:
            orders(sides, window, rng)
    sides.restore(sides.save())
    out = [str(getattr(window, t.split('.')[1])) if t.startswith('window.') else t for t in tokens]
    return window, out


def pointer(sides, name, rng):
    """&button:NAME; of the four items one that is on offer."""
    window = sides.window_now
    found = [i for i, data, click in window.buttons if click == name and
             int.from_bytes(data[sides.types.field(element(sides), 'id')[0]:][:2], 'little')
             - FIRST_WIDGET < (min(window.count, VISIBLE) if name == 'purchase_select' else BUTTONS)]
    return ('region', 'window_widgets', rng.choice(found))


def capacity(sides):
    """purchase_capacity of the two sides without the room of the widgets."""
    count = next(r for r in sides.regions if r.name == 'window_widgets').count
    out = []
    for side, size in enumerate(sizes(sides)):
        out.append(sides.script.get(side, 'purchase_capacity', 4) + count * size)
    return out
