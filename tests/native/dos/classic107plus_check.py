#!/usr/bin/env python3
""""1.0.7+" (classic107plus): the rules on the files, and the two changes of
the program.

  python3 tests/native/dos/classic107plus_check.py [PART ...]
      PART: rules texts repeat decay store program

  rules    the files of v1.07 as the launcher makes them from v1.0 (our
           patch); every rule of src/native/patches/classic107plus.json
           applies; all 66 scenarios load in the translated v1.07 program,
           before and after, and in the original under the emulator, which
           agrees; what each scenario gives is counted and compared with what
           the rules are for. Rejections: a changed place is refused, a second
           application is refused, and each rule left out is noticed.
  texts    the words and figures of the rules of item D, against the table of
           structures of the program
  repeat   --repeating-reinforcements (H2): mission 8 of Harkonnen, the passes
           of house_update_all of the original and of the translation
  decay    --slabs-stop-decay (H3): a building wholly on slabs and one that is
           not, the passes of structure_update_all of both
  store    the launcher's store makes the same files as the Python tool, and
           the program starts a mission on them
  program  the two option words reach their switches (gdb), and in the
           translated program a reinforcement with a + comes twice only with
           the word

In "repeat" and "decay" the original is the control: without the switch the
translation does what it does, and with the switch it does not. A switch wired
the other way round therefore fails both halves.

Needs the map of the identical relink of v1.07, the game folder binaries/
game-v1.0, unicorn, gdb and cmake (status 77 without).
"""
import os
import sys

os.environ['DIFF_VERSION'] = 'v107'
sys.dont_write_bytecode = True

import collections  # noqa: E402
import contextlib  # noqa: E402
import copy  # noqa: E402
import ctypes  # noqa: E402
import functools  # noqa: E402
import io  # noqa: E402
import json  # noqa: E402
import multiprocessing  # noqa: E402
import re  # noqa: E402
import shutil  # noqa: E402
import struct  # noqa: E402
from concurrent.futures import ProcessPoolExecutor  # noqa: E402
from pathlib import Path  # noqa: E402

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / 'tools'))
import builds  # noqa: E402
import slots  # noqa: E402
import dune2_classic107plus as plus  # noqa: E402
import dune2_store_patch as store  # noqa: E402

V100 = ROOT / 'binaries/game-v1.0'
PATCH = ROOT / 'src/native/patches/v100-v107.bin'
WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/classic107plus'))
failures = []


def check(what, ok):
    print('%s %s' % ('ok  ' if ok else 'FAIL', what), flush=True)
    if not ok:
        failures.append(what)


@functools.cache
def v107_archives():
    """{name: bytes} of the PAK files of v1.07, made as the launcher does. Not to be changed."""
    old = {name: (V100 / name).read_bytes() for name in store.ARCHIVES}
    new, _ = store.decode(PATCH.read_bytes(), old)
    all_of = {p.name.upper(): p.read_bytes() for p in V100.glob('*.PAK')}
    all_of.update(new)
    return all_of


def members_of(archives):
    files = {}
    for name in sorted(archives):
        for member, data in plus.split_pak(archives[name]):
            files[member.upper()] = data
    return files


def patched(archives, table=None):
    result = dict(archives)
    result.update(plus.apply(archives, table))
    return result


def without(table, ident):
    return dict(table, rules=[r for r in table['rules'] if r['id'] != ident])


@functools.lru_cache(maxsize=4)
def members(which):
    """The files of v1.07: before the rules, after them, or after all but the rule named."""
    if which == 'before':
        return members_of(v107_archives())
    table = plus.load()
    return members_of(patched(v107_archives(), table if which == 'after' else without(table, which)))


def refused(archives, table):
    try:
        plus.apply(archives, table)
    except plus.Refused as error:
        return str(error)
    return None


# ---------------------------------------------------------------- the machines

class Game:
    """The translated program of v1.07 and the original, side by side."""

    def __init__(self):
        import function_diff_core as core
        import function_diff_real as real
        engine_program()
        types = json.loads((core.WORK / 'types.json').read_text())
        self.real = real
        self.sides = core.Sides(core.WORK / 'game.so', types)
        self.files = real.Files()
        self.sides.reset()
        self.sides.plant(self.files.stubs(False) + [core.Stub('message_bar_update'), core.Stub('audio_voice_request')])
        self.pristine = self.sides.save()

    def load(self, files, name, finish=False, on=()):
        """The mission of a scenario file; returns what differs between the
        original and the translation."""
        self.files.files = files
        self.sides.restore(self.pristine)
        # the flags of choices.c are part of the saved state of the host
        for flag in on:
            switch(self, flag, True)
        self.sides.set_int('clock_game_ticks', 1000, 4)
        owner = 'HAO'.index(name[4])
        differences = self.real.load(self.sides, self.files, int(name[5:8]), owner, finish=finish)
        if finish:
            self.sides.point('house_current', 'house_pool', owner)
        return [x for x in differences if not x[0].startswith(('_OvrDosHandle', 'driver_'))]

    def records(self, name, count, host=False):
        region = next(r for r in self.sides.regions if r.name == name)
        dos, native = self.sides.types.dos_size(region.element), self.sides.types.host_size(region.element)
        if host:
            return [ctypes.string_at(region.host + i * native, native) for i in range(count)]
        return [bytes(self.sides.m.uc.mem_read(region.dos + i * dos, dos)) for i in range(count)]

    def variable(self, name, length, host=False):
        if host:
            return ctypes.string_at(self.sides.base + self.sides.symbols[name][0], length)
        return bytes(self.sides.m.uc.mem_read(self.sides.public[name], length))

    def reinforcements(self, host=False):
        """[(slot, unit index, location, left, between, repeat)] of the used ones."""
        record = self.sides.variables['scenario']
        if host:
            at = next(a for f, a, _, _ in self.sides.types.records[record[1]][2] if f == 'reinforcements')
        else:
            at = self.sides.types.field(record, 'reinforcements')[0]
        data = self.variable('scenario', at + 16 * 10, host)[at:]
        rows = [struct.unpack_from('<5H', data, 10 * i) for i in range(16)]
        return [(i,) + row for i, row in enumerate(rows) if row[0] != 0xffff]

    def summary(self):
        """What a loaded mission holds, as counts."""
        counts = collections.Counter()
        units = self.records('unit_pool', 102)
        for record in units:
            if struct.unpack_from('<H', record, 4)[0] & 1:
                counts['unit', record[8], record[2]] += 1
        for record in self.records('structure_pool', 79):
            if struct.unpack_from('<H', record, 4)[0] & 1:
                counts['structure', record[8], record[2]] += 1
        for record in self.records('team_pool', 16):
            if struct.unpack_from('<H', record, 2)[0]:
                counts['team', struct.unpack_from('<H', record, 16)[0], struct.unpack_from('<H', record, 10)[0]] += 1
        for record in self.records('house_pool', 6):
            if struct.unpack_from('<H', record, 4)[0] & 1:
                house = struct.unpack_from('<H', record, 0)[0]
                counts['limit', house] = struct.unpack_from('<H', record, 8)[0]
                counts['credits', house] = struct.unpack_from('<H', record, 18)[0]
        for _slot, index, location, left, _between, repeat in self.reinforcements():
            unit = units[index]
            counts['reinforcement', unit[8], unit[2], location, left, repeat] += 1
        for kind, stock in enumerate(struct.unpack('<27h', self.variable('starport_stock', 54))):
            if stock:
                counts['stock', kind] = stock
        bloom = struct.unpack('<H', self.variable('bloom_image', 2))[0] & 255
        counts['blooms',] = sum(record[0] == bloom for record in self.records('map_records', 4096))
        return dict(counts)


# ---------------------------------------------------------------- several at a time
# A process of the pool has a Game of its own. It is a fork, made when the
# program is built and the archives are decoded.

GAME = []


def begin():
    GAME.append(Game())


def scenario(which, name):
    """What differs when it is loaded, and what it gives."""
    differences = GAME[0].load(members(which), name)
    return repr(differences[:2]) if differences else '', GAME[0].summary()


def left_out(ident, right):
    """Does a scenario of right, {name: summary}, give something else without the rule?"""
    return any(scenario(ident, name)[1] != summary for name, summary in right.items())


def part(name):
    """A whole part: what it prints, and its failures."""
    failures.clear()
    with contextlib.redirect_stdout(io.StringIO()) as text:
        {'texts': texts, 'repeat': repeat, 'decay': decay}[name](GAME[0])
    return text.getvalue(), failures


# ---------------------------------------------------------------- rules

def total(summary, kind):
    return sum(n for key, n in summary.items() if key[0] == kind)


def rules(pool):
    archives = v107_archives()
    table = plus.load()
    after_archives = patched(archives, table)
    before, after = members('before'), members('after')
    changed = sorted(n for n in before if before[n] != after[n])
    scenarios = sorted(n for n in before if n.startswith('SCEN'))
    by_rule = {r['id']: [p[0] for p in r['places']] for r in table['rules']}
    check('%d rules apply to the v1.07 files made from v1.0; %d members changed; %d bytes of texts in the rules'
          % (len(table['rules']), len(changed), plus.literals(table)),
          len(scenarios) == 66 and set(changed) == {m for members in by_rule.values() for m in members})

    loads = {(which, name): pool.submit(scenario, which, name) for name in scenarios for which in ('before', 'after')}
    unlike = [(name, load.result()[0]) for (_which, name), load in loads.items() if load.result()[0]]
    old, new = ({name: loads[which, name].result()[1] for name in scenarios} for which in ('before', 'after'))
    check('all 66 scenarios load, before and after, alike in the translation and the original %s' % unlike[:2],
          not unlike)

    def lines(name, section):
        try:
            all_lines, first, end = plus.section_lines(before[name], section)
        except plus.Refused:
            return []
        return [line.decode('latin-1').strip() for line in all_lines[first:end] if b'=' in line]

    # teams: before only those on foot, after every line, as far as the pool has room (16)
    team_lines = {n: lines(n, 'TEAMS') for n in scenarios}
    foot = sum(min(16, sum(',Foot,' in line for line in team_lines[n])) for n in scenarios)
    every = sum(min(16, len(team_lines[n])) for n in scenarios)
    made = [sum(total(s[n], 'team') for n in scenarios) for s in (old, new)]
    check('A: teams made %d -> %d (lines with Foot %d, all team lines %d)' % (made[0], made[1], foot, every),
          made == [foot, every] and every > foot
          and not any(key[0] == 'team' and key[2] != 0 for n in scenarios for key in old[n]))

    limited = sorted({m for ident, members in by_rule.items() if ident.startswith('max-units') for m in members})
    limits = [(n, key[1], old[n][key], new[n][key]) for n in limited for key in old[n]
              if key[0] == 'limit' and old[n][key] != new[n][key]]
    print('     B: unit limits %s' % ', '.join('%s house %d %d->%d' % (n[4:8], h, a, b) for n, h, a, b in limits))
    check('B: ten computer houses get the limit of their line (20 or 25) in place of 39',
          len(limits) == 10 and all(a == 39 and b in (20, 25) for _n, _h, a, b in limits))

    check('C: SCENA005 has 4 blooms, not 5',
          old['SCENA005.INI']['blooms',] == 5 and new['SCENA005.INI']['blooms',] == 4)
    shown = {n: (total(old[n], 'reinforcement'), total(new[n], 'reinforcement'),
                 total(old[n], 'unit') - total(new[n], 'unit')) for n in by_rule['old-reinforcements']}
    # units made: the one reinforcement of the lines behind ";" and the rest of
    # those the house's limit let in (nine; in H004 five)
    check('C: the lines behind ";" gave one reinforcement and units that stay off the map, now none: %s' % shown,
          shown == {n: (1, 0, 5 if n == 'SCENH004.INI' else 9) for n in by_rule['old-reinforcements']})

    def devastators(summary):
        return sum(c for key, c in summary.items() if key[0] == 'reinforcement' and key[2] == 11)

    shown = {n: (devastators(old[n]), devastators(new[n])) for n in by_rule['devastator']}
    check('C: the Devastator of H017, H018, H019 is a reinforcement: %s' % shown,
          all(v == (0, 1) for v in shown.values()))
    # the side effect of B: a reinforcement is a unit from the start, and a
    # house at its limit is refused it when the scenario is read
    shown = {n[4:8]: (total(old[n], 'reinforcement'), total(new[n], 'reinforcement')) for n in limited}
    print('     B: reinforcements made when the scenario is read, before and after the limit: %s' % shown)
    check('C: the starport of the nine last missions has Thopters in stock',
          all(('stock', 1) not in old[n] and new[n].get(('stock', 1), 0) > 0 for n in by_rule['starport-thopter']))

    def of_type(summary, kind, house, row):
        return sum(c for key, c in summary.items() if key[0] == kind and key[1] == house and key[2] == row)

    troopers = [sum(of_type(s[n], 'reinforcement', 1, 3) for n in by_rule['atreides-infantry']) for s in (old, new)]
    infantry = [sum(of_type(s[n], 'reinforcement', 1, 2) for n in by_rule['atreides-infantry']) for s in (old, new)]
    check('C: reinforcements of Atreides Troopers %d -> %d, Infantry %d -> %d' % (*troopers, *infantry),
          troopers == [16, 0] and infantry[1] - infantry[0] == 16)
    wor = [sum(of_type(s[n], 'structure', 1, 7) for n in by_rule['atreides-barracks']) for s in (old, new)]
    barracks = [sum(of_type(s[n], 'structure', 1, 10) for n in by_rule['atreides-barracks']) for s in (old, new)]
    check('C: Atreides WOR %d -> %d, Barracks %d -> %d' % (*wor, *barracks),
          wor == [5, 0] and barracks[1] - barracks[0] == 5)
    o21, o22 = 'SCENO021.INI', 'SCENO022.INI'
    got = tuple(s[o21]['limit', h] for s in (old, new) for h in (0, 1))
    check('C: SCENO021 limits of Harkonnen and Atreides %d, %d -> %d, %d' % got, got == (22, 17, 25, 25))
    got = (old[o22]['credits', 2], new[o22]['credits', 2])
    check('C: SCENO022 the credits of Ordos, the player, %d -> %d' % got, got == (1500, 1000))
    untouched = [n for n in scenarios if n not in changed and old[n] != new[n]]
    check('no other scenario gives other counts %s' % untouched[:3], not untouched)

    broken = dict(archives)
    pak = plus.split_pak(broken['SCENARIO.PAK'])
    entry = next(e for e in pak if e[0] == 'SCENA008.INI')
    assert b',Track,' in entry[1]
    entry[1] = entry[1].replace(b',Track,', b',Track,1', 1)
    broken['SCENARIO.PAK'] = plus.join_pak(pak)
    why = refused(broken, table)
    check('rejection: a changed team line is refused (%s)' % why, why is not None and 'SCENA008' in why)
    why = refused(after_archives, table)
    check('rejection: files with the rules applied are refused (%s)' % why, why is not None)
    wrong = copy.deepcopy(table)
    wrong['rules'][0]['places'][0][2] = '0' * 64
    check('rejection: another digest is refused', refused(archives, wrong) is not None)

    without_it = {rule['id']: pool.submit(left_out, rule['id'], {name: new[name] for name in by_rule[rule['id']]})
                  for rule in table['rules'] if rule['item'] != 'D'}
    unnoticed = [ident for ident, noticed in without_it.items() if not noticed.result()]
    check('rejection: each rule of A, B, C left out is noticed by the counts %s' % unnoticed, not unnoticed)


# ---------------------------------------------------------------- texts

def decode(data):
    """text_decode of the program (textcode.c, textdata.c)."""
    source = (ROOT / 'src/dune2-v107/engine/text/textdata.c').read_text()
    tables = re.findall(r'\{(.*?)\};', source, re.S)
    first, second = (''.join(eval(c) for c in re.findall(r"'(?:\\.|[^'])'", re.sub(r'/\*.*?\*/', '', t, flags=re.S)))
                     for t in tables[:2])
    out = []
    for byte in data:
        if byte & 128:
            byte &= 127
            out += first[byte >> 3], second[(byte >> 3) * 8 + (byte & 7)]
        else:
            out.append(chr(byte))
    return ''.join(out)


def text_faults(files, power):
    """The places of item D that are wrong in these files."""
    faults = []

    def string(name, number):
        data = files[name]
        start = struct.unpack_from('<H', data, 2 * number)[0]
        return decode(data[start:data.index(0, start)])
    for name, number, right in (('DUNE.ENG', 197, 'Ornithopter'), ('DUNE.ENG', 16, ' incompatible '),
                                ('DUNE.ENG', 338, ' incompatible '), ('MESSAGE.ENG', 12, 'Starport: ')):
        if right not in string(name, number):
            faults.append((name, number))
    figures = 0
    for name in ('MENTATA.ENG', 'MENTATH.ENG', 'MENTATO.ENG'):
        for piece in files[name].split(b'\0'):
            found = re.match(r'([\w-]+)\.wsa[*?][^\r]*\rPower Needs: (\d+)', decode(piece), re.I)
            if found and found.group(1).lower() in power:
                figures += 1
                if int(found.group(2)) != power[found.group(1).lower()]:
                    faults.append((name, found.group(1), int(found.group(2))))
    return faults, figures


def texts(game):
    table = plus.load()
    # the power of each type, from the table of the original in memory
    m = game.sides.m
    base = game.sides.public['structure_types']
    power = {}
    for row in range(19):
        offset, segment = struct.unpack('<HH', bytes(m.uc.mem_read(base + 96 * row + 8, 4)))
        picture = bytes(m.uc.mem_read(segment * 16 + offset, 16)).split(b'\0')[0].decode()
        power[picture.split('.')[0].lower()] = struct.unpack('<h', bytes(m.uc.mem_read(base + 96 * row + 0x38, 2)))[0]
    check('D: the program takes 10 for the Barracks and 50 for the Starport',
          (power.get('barrac'), power.get('starport')) == (10, 50))
    faults, figures = text_faults(members('before'), power)
    print('     D: before, %d places wrong (%d figures read): %s' % (len(faults), figures, faults))
    after, _ = text_faults(members('after'), power)
    check('D: after, every figure of the three mentats is the table\'s and the four words are right %s' % after,
          len(faults) == 10 and not after and figures == 42)
    unnoticed = [r['id'] for r in table['rules'] if r['item'] == 'D'
                 and not text_faults(members(r['id']), power)[0]]
    check('rejection: each rule of D left out is noticed %s' % unnoticed, not unnoticed)


# ---------------------------------------------------------------- the switches

def switch(game, name, on):
    """Set a flag of choices.c of the translation (the original has none)."""
    ctypes.c_bool.from_address(game.sides.base + game.sides.symbols[name][0]).value = on


def passes(game, number, function, ticks, observe):
    """Call a function of both sides number times, the clock of the game moving
    on; observe(host) after each."""
    seen = ([], [])
    for i in range(1, number + 1):
        game.sides.set_int('clock_game_ticks', 1000 + i * ticks, 4)
        # house_update_all leaves house_current empty; in the game the passes
        # over units and structures set it again before the next call
        game.sides.point('house_current', 'house_pool', 0)
        game.sides.call(function, [], limit=200_000_000)
        for host in (False, True):
            seen[host].append(observe(host))
    return seen


def repeat(game):
    files = members('before')
    # which reinforcements with a + are made at all: the unit of a house that
    # holds nothing in the mission (the Sardaukar of missions 8 to 10, 20 and
    # 21) is refused when the scenario is read, so there is nothing to repeat
    made = {}
    for name in sorted(n for n in files if n.startswith('SCEN')):
        want = {int(n) for n in re.findall(rb'^(\d+)=[^\r\n]*[0-9]\+', files[name], re.M)}
        if not want:
            continue
        differences = game.load(files, name)
        got = want & {r[0] for r in game.reinforcements()}
        if differences or got not in (set(), want):
            made[name] = ('?', sorted(got), differences[:1])
        elif got:
            made[name] = len(got)
    print('     H2: entries with a + that are made: %s' % made)
    check('H2: a + line gives a reinforcement only in the last mission of each house',
          sorted(made) == ['SCENA022.INI', 'SCENH022.INI', 'SCENO022.INI'] and set(made.values()) == {10})
    scenario = 'SCENH022.INI'
    line = b'2=Atreides,Siege Tank,Enemybase,12+'
    check('H2: mission 22 of Harkonnen has the line %s' % line.decode(), line in files[scenario])
    slot = 2
    first = 12 * 6 + 1                          # passes of 600 ticks

    def observe(host):
        rows = {r[0]: r[1:] for r in game.reinforcements(host)}
        return rows.get(slot)

    results = {}
    for on in (False, True):
        # the switch is asked while the scenario is read
        game.load(files, scenario, finish=True, on=['reinforcements_repeat'] if on else [])
        loaded = observe(True)
        original, translated = passes(game, 2 * first + 5, 'house_update_all', 600, observe)
        switch(game, 'reinforcements_repeat', False)
        changes = []
        for side in (original, translated):
            previous, arrivals = loaded[0], []
            for i, row in enumerate(side, 1):
                if (row and row[0]) != previous:
                    arrivals.append(i)
                    previous = row and row[0]
            changes.append((arrivals, side[-1]))
        results[on] = changes
        print('     H2 switch %s: a new unit or none in the slot at pass %s (original), %s (translation)' % (
            'on' if on else 'off', changes[0][0], changes[1][0]))
    (off_original, off_translated), (on_original, on_translated) = results[False], results[True]
    check('H2 off: one arrival, at pass %d, as the original, and the slot is empty' % first,
          off_translated[0] == off_original[0] == [first] and off_translated[1] is None)
    check('H2 on: arrivals at passes %d and %d, twice the time of the file; the original has one' % (first, 2 * first),
          on_translated[0] == [first, 2 * first] and on_original[0] == [first])
    # the row: unit, location, left, between, repeat
    check('H2 on: the slot holds the next unit, its time running and repeat still set: %s' % (on_translated[1],),
          on_translated[1] is not None and on_translated[1][3] == first and on_translated[1][4] == 1)


def decay(game):
    files = members('before')
    windtrap, house = 9, 0

    def place(tile, ground):
        region = next(r for r in game.sides.regions if r.name == 'map_records')
        data = struct.pack('<BBBB', ground, 0, 0, 0)
        game.sides.m.uc.mem_write(region.dos + 4 * tile, data)
        ctypes.memmove(region.host + 4 * tile, data, 4)

    def state(index, host):
        record = game.records('structure_pool', index + 1, host)[index]
        return struct.unpack_from('<h', record, 14)[0], struct.unpack_from('<H', record, 4)[0] >> 10 & 1

    def used():
        return [i for i, r in enumerate(game.records('structure_pool', 79)) if r[4] & 1]

    results = {}
    for on in (False, True):
        game.load(files, 'SCENH008.INI', finish=True)
        game.sides.set_int('campaign_level', 7)
        slab = struct.unpack('<H', game.variable('slab_image', 2))[0]
        rock = next(t for t in range(64 * 20, 4096) if int(str(game.sides.call('Terrain_Type', [t])[0]), 16) == 4)
        rock_ground = game.records('map_records', rock + 1)[rock][0]
        # two plots of slabs; in the second one tile of rock under the building
        plots = [20 * 64 + 20, 20 * 64 + 30]
        for plot in plots:
            for y in range(-1, 3):
                for x in range(-1, 3):
                    place(plot + 64 * y + x, slab & 255)
        place(plots[1] + 65, rock_ground)
        switch(game, 'slabs_stop_decay', on)
        before = used()
        for plot in plots:
            game.sides.call('structure_create', [-1, windtrap, house, plot], limit=200_000_000)
        made = [i for i in used() if i not in before]
        if len(made) != 2:
            switch(game, 'slabs_stop_decay', False)
            check('H3: two windtraps are placed (%s)' % made, False)
            return
        start = [[state(i, host) for i in made] for host in (False, True)]
        passes(game, 8, 'structure_update_all', 11000, lambda host: None)
        end = [[state(i, host) for i in made] for host in (False, True)]
        switch(game, 'slabs_stop_decay', False)
        results[on] = (start, end)
        print('     H3 switch %s, (hit points, decays) of the windtrap on slabs and of the other: original %s -> %s, '
              'translation %s -> %s' % ('on' if on else 'off', start[0], end[0], start[1], end[1]))
    start, end = results[False]
    check('H3 off: as the original, and both lose hit points',
          start[0] == start[1] and end[0] == end[1] and all(e[0] < s[0] for s, e in zip(start[1], end[1])))
    start, end = results[True]
    check('H3 on: the one wholly on slabs keeps its hit points, the other loses them; the original takes from both',
          end[1][0][0] == start[1][0][0] and start[1][0][1] == 0 and end[1][1][0] < start[1][1][0]
          and all(e[0] < s[0] for s, e in zip(start[0], end[0])))


# ---------------------------------------------------------------- the store

STORE_DRIVER = r"""
#include "app/store.h"
#include <stdio.h>
int main(int argc, char **argv) {
    char folder[STORE_PATH], reason[STORE_REASON];
    if (argc != 3 || store_link(argv[1], folder, reason) < 0)
        return 2;
    int count;
    const StoreFile *files = store_files(FILES_V107_PLUS, &count);
    if (!files) {
        puts(store_missing(FILES_V107_PLUS));
        return 1;
    }
    for (int i = 0; i < count; i++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", argv[2], files[i].name);
        FILE *f = fopen(path, "wb");
        if (!f || fwrite(files[i].data, 1, files[i].size, f) != files[i].size || fclose(f))
            return 3;
    }
    return 0;
}
"""


def store_part():
    from adaptations_check import run
    out = builds.launcher()
    (WORK / 'driver.c').write_text(STORE_DRIVER)
    made = run('gcc', '-std=gnu17', '-I', ROOT / 'src/native', WORK / 'driver.c', out / 'libdune_files.a',
               '-o', WORK / 'driver')
    check('the store builds %s' % made.stderr[-500:], made.returncode == 0)
    folder = WORK / 'plus-files'
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    done = run(WORK / 'driver', V100, folder)
    expected = patched(v107_archives())
    unequal = [n for n, data in expected.items() if not (folder / n).is_file() or (folder / n).read_bytes() != data]
    check('store: FILES_V107_PLUS made from a folder of v1.0 has the %d archives of the Python tool %s %s'
          % (len(expected), unequal, done.stdout), done.returncode == 0 and not unequal)
    status, text = play('on-plus', mission_script() + 'wait 5\nfacts\nquit\n',
                        game_folder(WORK / 'game-plus', {n: (folder / n).read_bytes() for n in expected}))
    check('store: the program starts the first mission on these files (exit %d): %s'
          % (status, re.findall('^facts .*', text, re.M)[-1:] or text[-600:]),
          status == 0 and 'mission=1 house=1' in text)


# ---------------------------------------------------------------- the program of the engine

def game_folder(place, archives):
    """A copy of the game folder of v1.0 with these archives in it."""
    shutil.rmtree(place, ignore_errors=True)
    shutil.copytree(V100, place)
    for name, data in archives.items():
        (place / name).write_bytes(data)
    return place


@functools.cache
def engine_program():
    """The translated v1.07 program on the host, built as the comparisons are
    (function_diff_core.build(), with the translation of builds.py), and its
    game.so and types.json beside it."""
    import function_diff_core as core
    core.WORK.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(core.WORK / 'cm', ignore_errors=True)
    core.run('cmake', '-S', ROOT / 'src/native/dos', '-B', core.WORK / 'cm', '-G', 'Ninja', '-DWINDOW=OFF',
             '-DCMAKE_POSITION_INDEPENDENT_CODE=ON', '-DDUNE2_V107=ON', '-DCMAKE_BUILD_TYPE=RelWithDebInfo',
             '-DCMAKE_C_FLAGS=' + core.FLAGS, '-DDUNE2_TRANSLATED=%s' % builds.translated('v107'),
             '-DDUNE2_LOWER_INCLUDE=%s' % (ROOT / 'src/native/dos/include'))
    core.types_of(core.compile_and_link(core.WORK / 'game.so'))
    return core.WORK / 'cm/dune2'


def play(name, script, game, options=(), debugger=(), scenario=None):
    from adaptations_check import run
    place = WORK / name
    shutil.rmtree(place, ignore_errors=True)
    saves = place / 'saves'
    saves.mkdir(parents=True)
    if scenario:
        (saves / 'SCENA001.INI').write_bytes(scenario.replace('\n', '\r\n').encode())
    (saves / 'OPTIONS.CFG').write_bytes(bytes.fromhex('01000100020000000000'))
    (place / 'script.txt').write_text(script)
    done = run(*debugger, engine_program(), '--headless', '--virtual-clock', '--clock', '1992-12-01 12:00:00',
               '--mute', '--script', 'script.txt', '--saves', 'saves', *options, game, cwd=place, timeout=1800)
    return done.returncode, done.stdout + done.stderr


# ---------------------------------------------------------------- the program

SCENARIO = """[BASIC]
TacticalPos=1300
CursorPos=1300
LoseFlags=0
WinFlags=0
MapScale=0
[MAP]
Seed=353
[Atreides]
Quota=0
Credits=1000
Brain=Human
MaxUnit=25
[STRUCTURES]
ID000=Atreides,Const Yard,256,1630
[REINFORCEMENTS]
1=Atreides,Quad,Homebase,1+
"""


def mission_script():
    """The clicks of play/next.script into the first mission of Atreides."""
    lines = (HERE / 'play/next.script').read_text().splitlines()
    end = next(i for i, line in enumerate(lines) if line.startswith('at ') and float(line[3:]) > 100)
    return '\n'.join(line for line in lines[:end] if not line.startswith(('frame', '#'))) + '\n'


def program():
    folder = game_folder(WORK / 'game-v107', v107_archives())

    # The words and the switches, under the debugger.
    functions = ['dos_repeat_reinforcements', 'dos_stop_decay_on_slabs']

    def word(option, wanted):
        debugger = ['gdb', '-batch', '-nx', '-ex', 'set breakpoint pending on']
        for function in functions:
            debugger += ['-ex', 'break %s' % function]
        debugger += ['-ex', 'run', '-ex', 'bt 1', '-ex', 'kill', '--args']
        _status, text = play('word-%d' % wanted, 'quit\n', folder, [option], debugger)
        hit = re.findall(r'^#0 .*?(dos_repeat_reinforcements|dos_stop_decay_on_slabs)', text, re.M)
        check('%s calls %s (%s)' % (option, functions[wanted], hit), hit[:1] == [functions[wanted]])

    # A reinforcement with a +, one minute: it comes 70 s after the start, again
    # at 140 s. The unit of a reinforcement is counted from the moment it is
    # made, off the map: the next one as soon as the one before has come.
    script = mission_script() + 'wait 100\nfacts\nwait 75\nfacts\nquit\n'

    def quad(name, options, wanted):
        status, text = play(name, script, folder, options, scenario=SCENARIO)
        quads = []
        for line in re.findall('^facts .*', text, re.M):
            units = dict(word.split('=', 1) for word in line.split()[1:]).get('units', '')
            quads.append(sum(int(n) for kind, n in re.findall(r'\b(\d+):(\d+)', units) if kind == '15'))
            print('     %s: %s' % (name, line[:200]))
        check('program %s: Quads of the player after 100 s and 175 s are %s' % (name, quads),
              status == 0 and tuple(quads) == wanted)

    builds.together(lambda: quad('once', [], (1, 1)), lambda: quad('twice', ['--repeating-reinforcements'], (2, 3)),
                    lambda: word('--repeating-reinforcements', 0), lambda: word('--slabs-stop-decay', 1))


def main():
    wanted = sys.argv[1:] or ['rules', 'texts', 'repeat', 'decay', 'store', 'program']
    import dune2_port_emu_v107 as v107
    lacking = v107.missing() + ([] if (V100 / 'DUNE.PAK').is_file() else [str(V100)]) + \
        [tool for tool in ('gdb', 'cmake', 'ninja') if not shutil.which(tool)]
    try:
        import unicorn  # noqa: F401
    except ImportError:
        lacking.append('the Python package unicorn')
    if lacking:
        print('NOT RUN: no %s' % ', '.join(lacking))
        return 77
    WORK.mkdir(parents=True, exist_ok=True)
    # What all the processes have from the start.
    jobs = [lambda: builds.translated('v107'), v107_archives] + [builds.launcher] * ('store' in wanted)
    builds.together(*jobs)
    engine_program()
    slots.own()                 # the same for all the processes
    with ProcessPoolExecutor(builds.JOBS - 1, multiprocessing.get_context('fork'), begin) as pool:
        parts = [pool.submit(slots.placed, part, name) for name in ('repeat', 'decay', 'texts') if name in wanted]
        if 'rules' in wanted:
            rules(pool)
        for done in parts:
            text, wrong = done.result()
            print(text, end='')
            failures.extend(wrong)
    builds.together(*[run for name, run in (('store', store_part), ('program', program)) if name in wanted])
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
