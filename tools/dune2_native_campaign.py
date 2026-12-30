"""Pack only the stock v1.0 resources needed through the final campaign round."""
import configparser
import json
from pathlib import Path
import re
import struct
import sys
import zlib

import dune2_asset_export as fmt
from dune2_native_assets import archive
from dune2_text_table import expand, strings

ROOT = Path(__file__).resolve().parents[1] / 'src/dune2'
SOUND_HASH = '7f86259630dbdfc07f81dba4986723dc9a00545b1ddbf5b2c14242ebf6f692be'
DIGESTS = {
    'VOC': '7d1abc99efba007017e163a306a1e11df9a41a4cc45e1c6dfa099d81636575ea',
    'ATRE': 'c1aafc875fb03de63372de2c8dae2c807cc494f3ec11db166e69dc937a342c80',
    'ORDOS': 'f8f947648409ad8065796394c2a90b7e242862a372aadd7c30dbc7ec88306814',
    'HARK': '3334ce3f083c850860189c399a19005c67a0924afa9629f5714f3bd15ca6f993',
    'MERC': '772642c12a97d536689bc77e07c9fd1dca7c0ee33877ab59fdee9cabedd3ea0a',
    'DUNE': 'aa70446f4bc4f82675bc94a5f2706140c641d9e14afbcf7ad2a16b63746dc5c4',
    'INTRO': fmt.KNOWN_PAK_SHA256['INTRO.PAK'],
    'ENGLISH': '2a95e96c8302afdead2884b5822014f266ce2aac495f821bb08eaccf2f5fc0df',
    'SCENARIO': '937027b2e6195465dda36d0b3da6fd3e06e60ec178bfd4c68b3aa066cd8ffa5f',
    'MENTAT': '750356ff40f92d07ceceb0b355b0405791d02c0889c0bef33727cb519b0f200b',
    'INTROVOC': '272c8060265cf0ddfdf44fcead999caa393864b05a8476f7c1f75e270abc148c',
    'FINALE': 'c055be8d06df1a3477cf22f1459d11a9ce1c7d597ad079f65e19f9a76add8186',
}
HOUSES = ['Atreides', 'Ordos', 'Harkonnen']
FACTIONS = HOUSES + ['Sardaukar']
REPORTS = ('FARTR', 'FORDOS', 'FHARK', 'HARVEST', 'WIN1', 'LOSTBILD',
           'HEADQRTS', 'WIN2', 'LOSTVEHC', 'QUAD', 'LTANK', 'REPAIR', 'HVYFTRY', 'IX', 'PALACE', 'SARDUKAR')
UNITS = ['Soldier', 'Trooper', 'Infantry', 'Troopers', 'Trike', 'Raider Trike', 'Quad', 'Harvester', 'Tank', 'MCV', 'Launcher', 'Siege Tank',
         'Deviator', 'Devastator', 'Sonic Tank']


def quote(data):
    return json.dumps(data.decode('ascii'))


def record(*values):
    return '{' + ','.join(map(str, values)) + '}'


def scenario(resources, house, number):
    key = house[0]
    cfg = configparser.ConfigParser(interpolation=None)
    raw = resources[f'SCEN{key}{number:03}.INI']
    # The long keyless tail of SCENH002 is ignored by the DOS INI reader.
    lines = (line for line in raw.splitlines() if line.startswith(b'[') or b'=' in line)
    cfg.read_string(b'\n'.join(lines).decode('ascii'))
    return cfg


def forces(cfg, house):
    teams = []
    for _, value in cfg.items('TEAMS') if 'TEAMS' in cfg else ():
        owner, action, movement, minimum, maximum = value.split(',')
        # scenario_movement compares full names. Track and Wheel in
        # the shipped INIs fail to match Tracked and Wheeled.
        if movement in ('Track', 'Wheel'):
            continue
        fmt.need(owner in FACTIONS and owner != house and movement == 'Foot'
                 and action in ('Normal', 'Kamikaze')
                 and 0 < int(minimum) <= int(maximum) <= 80, 'unexpected team')
        teams.append(record(FACTIONS.index(owner), minimum, maximum, 3 if action == 'Kamikaze' else 0))
    fmt.need(len(teams) <= 16, 'too many teams')
    orders = []
    indices = set()
    for index, value in cfg.items('REINFORCEMENTS') if 'REINFORCEMENTS' in cfg else ():
        owner, kind, location, minutes = value.split(',')
        places = {'Enemybase': 6, 'Homebase': 7}
        # scenload.c reads the decimal prefix. Its repeat test examines
        # the already tokenized house name, so 20+ is a one-time arrival.
        # 32B4:0C04 skips a failed scenario_unit lookup. The spelling
        # in SCENH017..019 does not match unitdata.c's Devastator.
        if house == owner == 'Harkonnen' and kind == 'Devistator':
            fmt.need((location, minutes) == ('Homebase', '21'), 'unexpected misspelled order')
            continue
        if owner == 'Sardaukar':
            fmt.need((kind, location) == ('Troopers', 'Enemybase')
                     and minutes in ('12+', '14+', '20+', '30+', '30'), 'unexpected Sardaukar order')
        minutes = minutes.removesuffix('+')
        fmt.need(0 <= int(index) < 16 and int(index) not in indices and location in places
                 and 0 <= int(minutes) <= 5461,
                 'unexpected reinforcement')
        indices.add(int(index))
        orders.append(record(int(index), FACTIONS.index(owner), UNITS.index(kind),
                             places[location], int(minutes)))
    return record(len(teams), record(*(teams or ['{0}'])),
                  len(orders), record(*(orders or ['{0}'])))


def mission(resources, house, number=1):
    key = house[0]
    cfg = scenario(resources, house, number)
    basic, world = cfg['BASIC'], cfg['MAP']
    fmt.need(basic['MapScale'] in ('0', '1', '2') and basic['TimeOut'] == '0', 'unexpected scenario')
    level = 8 if number == 22 else (number + 1) // 3
    movies = [('HARVEST', 'WIN1', 'LOSTBILD'), ('HEADQRTS', 'WIN2', 'LOSTVEHC'),
              ('QUAD', 'WIN2' if house == 'Harkonnen' else 'WIN1',
               'LOSTVEHC' if house == 'Ordos' else 'LOSTBILD'),
              ('LTANK', 'WIN2', 'LOSTBILD'),
              ('REPAIR', 'WIN1' if house == 'Ordos' else 'WIN2', 'LOSTVEHC'),
              ('HVYFTRY', 'WIN1', 'LOSTBILD'), ('IX', 'WIN2', 'LOSTVEHC'),
              ('PALACE', 'WIN1', 'LOSTBILD'), ('SARDUKAR', 'WIN2', 'LOSTBILD')][level]
    for field, name in zip(('BriefPicture', 'WinPicture', 'LosePicture'), movies):
        fmt.need(basic[field] == name + '.WSA', 'unexpected scenario movie')
    army, worms = [], []
    for value in cfg['UNITS'].values():
        owner, kind, health, tile, facing, order = value.split(',')
        fmt.need(0 < int(health) <= 256 and 0 <= int(tile) < 4096, 'invalid unit')
        # MCV action slot 3 is Stop. Combat vehicles have Guard there.
        fmt.need(order in ('Ambush', 'Guard', 'Area Guard', 'Hunt', 'Attack') or
                 (kind == 'MCV' and order == 'Stop'), 'unknown order')
        if kind == 'Sandworm':
            fmt.need(owner == 'Fremen' and order in ('Area Guard', 'Ambush') and health == '256'
                     and facing == '64' and int(tile), 'unexpected worm')
            worms.append(record(int(tile), int(order == 'Ambush')))
            continue
        army.append(record(FACTIONS.index(owner), UNITS.index(kind), int(tile), (int(facing)+16)//32 % 8,
                           int(health), int(order=='Hunt'), int(order=='Area Guard'), int(order=='Ambush'), int(order=='Attack')))
    fmt.need(len(army) <= 40 and len(worms) <= 3, 'unit capacity exceeded')
    # scenload.c passes ID numbers to structure_create. Concrete is
    # terrain in DOS and never occupies a permanent structure slot.
    buildings, slabs, walls = {}, [], []
    occupied = set()
    yard_slot = None
    types = {'Const Yard': 'YARD', 'Concrete': 'SLAB', 'Windtrap': 'WINDTRAP', 'Refinery': 'REFINERY',
             'Barracks': 'BARRACKS', 'WOR': 'WOR', 'Outpost': 'OUTPOST', 'Spice Silo': 'SILO',
             'Light Fctry': 'LIGHT_FACTORY', 'Heavy Fctry': 'HEAVY_FACTORY',
             'Turret': 'TURRET', 'Repair': 'REPAIR_FACILITY', 'Hi-Tech': 'HI_TECH',
             'R-Turret': 'ROCKET_TURRET', 'Starport': 'STARPORT', 'IX': 'HOUSE_IX',
             'Palace': 'PALACE'}
    for code, value in cfg['STRUCTURES'].items():
        # SCENH008 has a stray ll4=Ordos without a structure type.
        if (house, number, code, value) == ('Harkonnen', 8, 'll4', 'Ordos'):
            continue
        if code.startswith('gen'):
            owner, kind = value.split(',')
            tile = code[3:]
            fmt.need(kind in ('Concrete', 'Wall'), 'unexpected ground record')
        else:
            owner, kind, _, tile = value.split(',')
        fmt.need(0 < int(tile) < 4096, 'bad structure tile')
        if code.startswith('gen'):
            target = walls if kind == 'Wall' else slabs
            target.append(record(FACTIONS.index(owner), int(tile)))
            continue
        value = record(FACTIONS.index(owner), types[kind], int(tile))
        # 32B4 scenario_load tests just the top-left cell before
        # creating each structure. O005 contains two duplicate sites.
        origin = int(tile)
        if origin in occupied:
            continue
        width = 3 if kind in ('Refinery', 'Heavy Fctry', 'Repair', 'Hi-Tech', 'Starport', 'Palace') else 2
        if kind in ('Turret', 'R-Turret'):
            width = 1
        area = {origin + x + 64*y for x in range(width) for y in range(3 if kind in ('Starport', 'Palace') else min(width, 2))}
        fmt.need(origin % 64 + width <= 64 and max(area) < 4096 and not area & occupied,
                 'partial structure overlap')
        occupied.update(area)
        slot = int(code[2:])
        fmt.need(code.startswith('id') and slot not in buildings, 'bad structure ID')
        buildings[slot] = value
        if kind == 'Const Yard' and owner == house:
            fmt.need(yard_slot is None and int(tile) == int(basic['CursorPos']),
                     'unexpected yard')
            yard_slot = slot
    count = max(buildings) + 1
    fmt.need(yard_slot is not None and count <= 80 and min(buildings) >= 0 and len(slabs) <= 102
             and len(walls) <= 124, 'bad starting base')
    structures = [buildings.get(i, '{0}') for i in range(count)]
    fmt.need(not world.get('Special'), 'special blooms are unsupported')
    blooms = [int(n) for n in world.get('Bloom', '0').split(',')]
    fields = [int(n) for n in world.get('Field', '0').split(',')]
    fmt.need(len(blooms) <= 13 and len(fields) <= 13 and all(0 <= t < 4096 for t in blooms+fields),
             'unexpected field or bloom')
    text = strings(resources['TEXT'+key+'.ENG'], house)
    limit = cfg[house].getint('MaxUnit', 39)
    if not limit:
        limit = 80 - sum(cfg[h].getint('MaxUnit', 39) for h in cfg if cfg[h].get('Brain', '').upper() == 'CPU')
    fmt.need(0 < limit <= 80, 'bad house unit limit')
    # Index by the DOS UnitType order (unit.h), including types the
    # opening scenarios cannot yet build. -1 is offered but sold out.
    stock = [0] * 27
    for name, value in cfg.items('CHOAM') if 'CHOAM' in cfg else ():
        # scenload.c skips unknown CHOAM names. The unit table spells
        # this one with a leading apostrophe, absent in 020 through 022.
        if number >= 20 and name == 'thopter' and value == ('5' if number == 22 else '3'):
            continue
        types = {'carryall': 0, 'launcher': 7, 'tank': 9, 'siege tank': 10, 'trike': 13, 'quad': 15,
                 'harvester': 16, 'mcv': 17}
        fmt.need(name in types and -1 <= int(value) <= 32767, 'unknown CHOAM item')
        stock[types[name]] = int(value)
    cpu_credits, unit_limits = [0]*4, [0]*4
    for i, owner in enumerate(FACTIONS):
        if owner == house:
            unit_limits[i] = limit
        elif owner in cfg and cfg[owner].get('Brain', '').upper() == 'CPU':
            cpu_credits[i] = cfg[owner].getint('Credits', 0)
            unit_limits[i] = cfg[owner].getint('MaxUnit', 39)
            fmt.need(0 <= cpu_credits[i] <= 65535 and 0 <= unit_limits[i] <= 80,
                     'invalid computer house')
    start = 4 * (level + 1)
    return record(json.dumps(house), quote(text[0]), *map(quote, text[start:start+3]),
                  basic['WinFlags'], basic['LoseFlags'], basic['MapScale'], world['Seed'],
                  basic['TacticalPos'], yard_slot, cfg[house]['Credits'], cfg[house]['Quota'],
                  record(*fields), blooms[0], len(army), record(*army),
                  record(*(blooms[1:] or [0])), len(structures), record(*structures),
                  len(slabs), record(*(slabs or ['{0}'])),
                  len(walls), record(*(walls or ['{0}'])),
                  record(*unit_limits), record(*cpu_credits), record(*stock),
                  forces(cfg, house), record(*(worms or ['{0}'])),
                  record(*(REPORTS.index(name) for name in movies)))


def help_book(data, house, save, movies, movie):
    """Validate the original byte records used by help_index and help_read."""
    key = house[0]
    raw = data['MENTAT'+key+'.ENG']
    fmt.need(raw[:4] == b'FORM' and raw[8:12] == b'MENT'
             and int.from_bytes(raw[4:8], 'big') + 8 == len(raw), 'bad Mentat FORM')
    chunks = fmt.iff_chunks(raw, 12, len(raw))
    fmt.need([tag for tag, _, _ in chunks] == [b'NAME', b'DESC', b'INFO']
             and chunks[2][2] == 12, 'bad Mentat chunks')
    (_, names, size), (_, desc, length), (_, info, _) = chunks
    count, expanded, packed = struct.unpack_from('>3I', raw, info)
    fmt.need(0 < size <= 1024 and 0 < expanded <= 1024, 'bad Mentat sizes')
    entries, articles = [], []
    at = names
    while at < names + size:
        n = raw[at]
        fmt.need(10 <= n <= min(127, names+size-at), 'bad topic size')
        entry = raw[at:at+n]
        at += n
        fmt.need(entry[-2] == 0 and entry[5] in b'01234' and entry[6] in b'01'
                 and all(32 <= c < 127 for c in entry[7:-2]), 'bad topic')
        entries.append(entry[-1])
        if entry[-1] > 8 or entry[6] == ord('0'):
            continue
        off = int.from_bytes(entry[1:5], 'big')
        end = raw.find(b'\0', off, desc+length)
        fmt.need(desc <= off < end <= 65535 and end-off <= packed, 'bad topic offset')
        article = expand(raw[off:end])
        name, sep, body = article.partition(b'*')
        fmt.need(sep and len(article) <= expanded, 'expected a looping topic')
        if entry[5] == ord('0'):
            fmt.need(name in (b'0', b'3'), 'unknown mission topic')
            articles.append(record(off, int(name), '0', '0', '{0}'))
        else:
            title, sep, text = body.partition(b'\f')
            fmt.need(sep and len(title) < 128 and text and len(text) < 1024
                     and all(c == 13 or 32 <= c < 127 for c in title+text), 'bad help article')
            stem = name.decode('ascii').upper()
            fmt.need(stem.endswith('.WSA') and stem in data, 'bad help image')
            if stem not in movies:
                movies[stem] = movie(stem[:-4])
            articles.append(record(off, -1, quote(title), quote(text), movies[stem]))
    fmt.need(len(entries) == count and len(articles) == 44
             and all(sum(v <= n for v in entries) > 11 for n in range(1, 9)), 'bad topic count')
    lines = strings(data['TEXT'+key+'.ENG'], house)
    advice = record(*(quote(lines[4*n+3]) for n in range(1, 10)))
    return record(save(raw[names:names+size]), size, advice, record(*articles))


def regions(data, array, picture, shape):
    # Pre-parse the same INI sections read by region_load. The original
    # order of duplicate conquests and arrow slots matters.
    array('Picture', 'map_art[4]', [
        picture(fmt.decode_cps(data[name + '.CPS'])['pixels'], 320, 200)
        for name in ('MAPMACH', 'PLANET', 'DUNEMAP', 'DUNERGN')])
    clicks = fmt.decode_cps(data['RGNCLK.CPS'])['pixels']
    cropped = b''.join(clicks[y*320+8:y*320+312] for y in range(24, 144))
    array('Picture', 'map_hits[1]', [picture(cropped, 304, 120)])
    for name, count in [('arrows', 9), ('pieces', 28)]:
        shapes = fmt.decode_shp(data[name.upper() + '.SHP'])
        fmt.need(len(shapes) == count, 'unexpected strategic map shapes')
        array('Picture', f'map_{name}[{count}]', map(shape, shapes))
    houses = []
    order = ['HAR', 'ATR', 'ORD', 'FRE', 'SAR', 'MER']
    for house in HOUSES:
        cfg = configparser.ConfigParser(interpolation=None)
        cfg.read_string(data['REGION' + house[0] + '.INI'].decode('ascii'))
        fmt.need(cfg.getint('INFO', 'TOTAL REGIONS') == 27, 'unexpected territory count')
        coords = [record(0, 0)]
        for piece in range(1, 28):
            x, y = map(int, cfg['PIECES'][str(piece)].split(','))
            fmt.need(0 <= x < 304 and 0 <= y < 120, 'unexpected territory location')
            coords.append(record(x + 8, y + 24))
        groups = []
        start = order.index(house[:3].upper())
        for group in range(1, 9):
            section = cfg['GROUP' + str(group)]
            changes, choices = [], []
            for name in order[start:] + order[:start]:
                if name not in section:
                    continue
                for piece in map(int, section[name].rstrip(',').split(',')):
                    fmt.need(1 <= piece <= 27, 'bad territory')
                    caption = section.get(f'TXT{piece}')
                    changes.append(record(order.index(name), piece, json.dumps(caption) if caption else 0))
            for i in range(1, 21):
                if f'REG{i}' not in section:
                    break
                piece, arrow, x, y = map(int, section[f'REG{i}'].rstrip(',').split(','))
                fmt.need(1 <= piece <= 27 and 0 <= arrow < 9 and
                         0 <= x <= 304 and 0 <= y <= 184, 'bad map arrow')
                choices.append(record(piece, arrow, x, y))
            fmt.need(0 < len(changes) <= 18 and 0 < len(choices) <= 20, 'bad region group')
            groups.append(record(len(changes), len(choices), record(*changes), record(*choices)))
        houses.append(record(record(*coords), record(*groups)))
    array('CampaignMap', 'campaign_maps[3]', houses)


def table(source, name):
    return source.split(name, 1)[1].split('= {', 1)[1].split('};', 1)[0]


def script_states(words, entries):
    """Frame shapes reachable in script.c, considering both sides of each test.

    A frame contains a saved entry marker and a word index after the call.
    Stack operands, results and callback return values remain unknown.
    """
    seen = set()
    todo = [(pc, 15, ()) for pc in entries]
    while todo:
        key = todo.pop()
        if key in seen:
            continue
        pc, sp, frames = key
        if not (0 <= pc < len(words) and 0 <= sp <= 15):
            continue
        seen.add(key)
        fmt.need(len(seen) <= 65535, 'unexpected script call graph')
        instr = words[pc]
        op = (instr >> 8) & 31
        pc += 1
        arg = 0
        if instr & 0x8000:
            op, arg = 0, instr & 0x7fff
        elif instr & 0x4000:
            arg = (instr & 255) - 256 * bool(instr & 128)
        elif instr & 0x2000:
            fmt.need(pc < len(words), 'missing script argument')
            arg = words[pc]
            pc += 1
        if op == 0:
            pc = arg
        elif op == 2 and arg == 1:  # PUSH_STATE FRAME
            frames += ((sp, pc+1),)
            sp -= 2
        elif op == 8 and arg == 1:  # POP_STATE FRAME
            if not frames:
                continue
            base, pc = frames[-1]
            if base != sp+2:
                continue
            frames = frames[:-1]
            sp = base
        elif 2 <= op <= 7:
            sp -= 1
        elif 8 <= op <= 11 or op == 17:
            sp += 1
        elif op == 12:
            sp += arg
        elif op == 13:
            sp -= arg
        elif op == 15:
            sp += 1
            todo.append((arg & 0x7fff, sp, frames))
        elif op >= 18:  # interrupted scripts are outside this save reader
            continue
        todo.append((pc, sp, frames))
    return seen


def script_frames(program, start, size, order, save):
    """Index allowed (object type, sp, chain of return addresses) by PC."""
    words = struct.unpack_from(f'>{size}H', program, start)
    masks = {}
    for kind, entry in enumerate(order):
        for state in script_states(words, [entry]):
            masks[state] = masks.get(state, 0) | (1 << kind)
    offsets, records = [], bytearray()
    for (pc, sp, frames), mask in sorted(masks.items()):
        while len(offsets) <= pc:
            offsets.append(len(records))
        records.extend(struct.pack('<IBB', mask, sp, len(frames)))
        for marker, ret in reversed(frames):
            records.extend(struct.pack('<BH', marker, ret))
    offsets.extend([len(records)] * (size+1-len(offsets)))
    return save(struct.pack(f'<{size+1}I', *offsets) + records)


def generate(folder):
    data = {}
    for name, digest in DIGESTS.items():
        data.update(archive(folder, name+'.PAK', digest))
    sound = archive(folder, 'SOUND.PAK', SOUND_HASH)
    blob = bytearray()
    lines = ['#include "classic/classic.h"']

    def save(raw):
        offset = len(blob)
        blob.extend(raw)
        return offset

    def picture(raw, w, h, count=1):
        fmt.need(len(raw) == w*h*count, 'bad image dimensions')
        return record(save(raw), w, h, count)

    def shape(s):
        return picture(s['pixels'], s['width'], s.get('height',8)) if s else '{0}'

    def array(kind, name, items):
        lines.append('const '+kind+' '+name+' = {\n'+',\n'.join(items)+'\n};')

    def pal(name, raw):
        lines.append('const Picture '+name+'_palette = '+picture(fmt.vga_rgb(raw), 768, 1)+';')

    def bank(name):
        raw = sound[name]
        fmt.need(120 < len(raw) <= 120 + 16384, 'bad driver resource size')
        return record(save(raw), len(raw))

    lines.append('const SoundFile alfx_image = '+bank('ALFX.DRV')+';')
    array('SoundFile', 'adl_banks[21]', [bank(f'DUNE{i}.ADL') for i in range(21)])
    # script_resource_load swaps ORDR in advance and DATA on fetch.
    # This file counts the FORM header in its declared size.
    for name, count, size in [('unit', 27, 2540), ('build', 19, 469), ('team', 6, 165)]:
        filename = name.upper() + '.EMC'
        program = data[filename]
        fmt.need(program[:4] == b'FORM' and program[8:12] == b'EMC2'
                 and int.from_bytes(program[4:8], 'big') == len(program), f'bad {filename}')
        chunks = fmt.iff_chunks(program, 12, len(program))
        fmt.need([(tag, n) for tag, _, n in chunks] == [(b'ORDR', count*2), (b'DATA', size*2)],
                 f'unexpected {filename} layout')
        order = struct.unpack_from(f'>{count}H', program, chunks[0][1])
        words = struct.unpack_from(f'<{size}H', program, chunks[1][1])
        fmt.need(max(order) < len(words), f'invalid {filename} entry')
        if name == 'build':
            # save.c emits this top-level POP_STATE FRAME for stopped
            # Palace, IX, Windtrap, Silo and Outpost scripts.
            for kind in (2, 6, 9, 17, 18):
                fmt.need(words[order[kind]+7] == 0x0148, 'missing passive building return')
        offset = script_frames(program, chunks[1][1], size, order, save)
        lines.append(f'const unsigned {name}_frames_offset = {offset};')
        # The recovered ScriptImage uses unsigned * for both tables.
        lines.append(f'unsigned {name}_entries[{count}] = ' + record(*order) + ';')
        lines.append(f'unsigned {name}_words[{size}] = ' + record(*words) + ';')
    regions(data, array, picture, shape)
    array('Mission', 'fifth_missions[3][3]', [
        record(*(mission(data, h, n) for n in range(11, 14))) for h in HOUSES])
    array('Mission', 'ninth_missions[3]', [mission(data, h, 22) for h in HOUSES])
    array('Mission', 'eighth_missions[3][2]', [
        record(*(mission(data, h, n) for n in (20, 21))) for h in HOUSES])
    array('Mission', 'seventh_missions[3][3]', [
        record(*(mission(data, h, n) for n in range(17, 20))) for h in HOUSES])
    array('Mission', 'sixth_missions[3][3]', [
        record(*(mission(data, h, n) for n in range(14, 17))) for h in HOUSES])
    array('Mission', 'fourth_missions[3][3]', [
        record(*(mission(data,h,n) for n in (8,9,10))) for h in HOUSES])
    array('Mission', 'third_missions[3][3]', [
        record(*(mission(data, h, n) for n in range(5, 8))) for h in HOUSES])
    array('Mission', 'missions[3]', [mission(data,h) for h in HOUSES])
    # mentat_manual_questions reads the active count from entry 0. The
    # table contains further unused entries beyond the question pool.
    manual = strings(data['PROTECT.ENG'], 'manual')
    count = int(manual[0])
    fmt.need(count == 25 and len(manual) >= 10 + count * 3, 'unexpected manual table')
    pictures = {}
    questions = []
    for i in range(count):
        question, name, answer = manual[10+3*i:13+3*i]
        key = name.decode('ascii').upper()
        if key not in pictures:
            frame = fmt.decode_wsa(data[key])['frames'][0]
            pictures[key] = picture(frame, 184, 112)
        fmt.need(len(answer) <= 80 and len(question) < 1024, 'invalid question')
        questions.append(record(quote(question), quote(answer), pictures[key]))
    array('ManualQuestion', 'manual_questions[25]', questions)
    array('char *const', 'manual_lines[10]', map(quote, manual[:10]))
    array('Mission', 'second_missions[3][3]', [
        record(*(mission(data,h,n) for n in (2,3,4))) for h in HOUSES])
    hints = strings(data['MESSAGE.ENG'], 'hints')
    fmt.need(len(hints) == 30 and all(len(hint) < 768 for hint in hints), 'unexpected hints')
    array('char *const', 'hint_texts[30]', map(quote, hints))
    array('char *const', 'game_text[336]', map(quote, strings(data['DUNE.ENG'], 'menu')))
    lines.append('const Picture choam = '+picture(fmt.decode_cps(data['CHOAM.CPS'])['pixels'],320,200)+';')
    lines.append('const Picture fame = '+picture(fmt.decode_cps(data['FAME.CPS'])['pixels'],320,200)+';')
    buttons = fmt.decode_shp(data['CHOAMSHP.SHP'])
    fmt.need(len(buttons) == 18, 'factory sprite table changed')
    array('Picture', 'factory_buttons[18]', map(shape, buttons))
    previews = []
    for name in ('SLAB', 'WINDTRAP', 'REFINERY', 'CONSTRUC', 'HEADQRTS', 'STORAGE', 'BARRAC', 'WOR', 'LITEFTRY', 'WALL', '4SLAB', 'HVYFTRY', 'TURRET', 'REPAIR', 'HITCFTRY', 'RTURRET', 'STARPORT', 'IX', 'PALACE'):
        wsa = fmt.decode_wsa(data[name+'.WSA'])
        previews.append(picture(wsa['frames'][0], 184, 112))
    array('Picture', 'factory_previews[BUILDING_KINDS]', previews)
    # Two foot units share a picture. The DOS strings use lower case.
    previews = []
    for name in ('infantry', 'hyinfy', 'trike', 'otrike', 'quad', 'ltank', 'harvest', 'mcv', 'rtank', 'carryall', 'htank',
                 'ordrtank', 'harktank', 'stank', 'orni'):
        wsa = fmt.decode_wsa(data[name.upper()+'.WSA'])
        previews.append(record(json.dumps(name+'.wsa'), picture(wsa['frames'][0], 184, 112)))
    array('UnitPreview', 'unit_previews[15]', previews)
    lines.append('const Picture gray_table = '+picture(data['GRAYRMAP.TBL'], 256, 1)+';')
    array('Picture', 'portraits[4]', [picture(fmt.decode_cps(data['MENTAT'+h+'.CPS'])['pixels'],320,200)
                                     for h in 'AOHM'])
    array('Picture', 'faces[4][15]', [record(*map(shape, fmt.decode_shp(data['MENSHP'+h+'.SHP'])[:15]))
                                     for h in 'AOHM'])
    lines.append('const Picture join_strip = '+picture(fmt.decode_cps(data['MISC.CPS'])['pixels'],320,200)+';')
    array('Picture', 'mentat_buttons[14]', map(shape, fmt.decode_shp(data['MENTAT.SHP'])))
    sprites = []
    for name in ['MOUSE', 'SHAPES', 'UNITS2', 'UNITS1', 'UNITS']:
        sprites.extend(fmt.decode_shp(data[name+'.SHP']))
    fmt.need(len(sprites)==354, 'sprite table changed')
    array('Picture', 'sprites[354]', map(shape, sprites))
    # image_for_house shifts entries of an embedded palette only.
    array('bool', 'sprite_has_palette[354]', [str(int(bool(s and s['flags'] & 1))) for s in sprites])
    tiles = fmt.decode_icn(data['ICON.ICN'], fmt.ICN_HIGH_NIBBLE_FIRST)['tiles']
    lines.append('const Picture icons = '+picture(b''.join(tiles),16,16,len(tiles))+';')
    array('int','group[27][90]',[record(*g) for g in fmt.decode_icon_map(data['ICON.MAP'])])
    font = fmt.decode_fnt(data['NEW6P.FNT'])
    array('Picture','small_glyphs[95]',map(shape,font['glyphs'][32:127]))
    pal('logo',data['WESTWOOD.PAL'])
    pal('intro',data['INTRO.PAL'])
    pal('advisor',data['BENE.PAL'])
    previous = None

    def movie(name):
        nonlocal previous
        key = name.upper()+'.WSA'
        m = fmt.decode_wsa(data[key],previous if key in fmt.CONTINUATION_SEEDS else None)
        previous = m['frames'][-1]
        return picture(b''.join(m['frames']),m['width'],m['height'],len(m['frames']))

    # meanwhil.c uses a held frame of the six-house sheet and one
    # pass through the Emperor animation. Captions use six DAC colours.
    intro_font = fmt.decode_fnt(data['INTRO.FNT'])
    palace_lines = strings(data['DUNE.ENG'], 'palace')[285:319]
    fmt.need(all(len(line) < 256 and line.count(b'\r') <= 1 and
                 all(32 <= ch <= 126 or ch == 13 for ch in line) for line in palace_lines),
             'invalid palace caption')
    fmt.need(max(data['INTRO.PAL']) == 63, 'unexpected palace fade range')
    def caption_glyph(g):
        if not g or not g['width']:
            return '{0}'
        fmt.need(max(g['pixels']) <= 6, 'unmapped INTRO.FNT ink')
        return picture(g['pixels'], g['width'], intro_font['height'])
    array('Picture', 'caption_glyphs[95]', map(caption_glyph, intro_font['glyphs'][32:127]))
    array('Picture', 'palace_movies[2]', [movie('MEANWHIL'), movie('EFINALA')])
    # HFINALC, OFINALB and OFINALC are continuation WSAs. Decode them
    # immediately after the film that supplies their first delta base.
    ending = ('AFINALA', 'AFINALB', 'HFINALA', 'HFINALB', 'HFINALC',
              'OFINALA', 'OFINALB', 'OFINALC', 'OFINALD', 'EFINALB')
    array('Film', 'ending_movies[10]', [record(json.dumps(k), movie(k)) for k in ending])
    lines.append('const Picture radar_static = '+movie('STATIC')+';')
    planets = [fmt.decode_cps(data[k+'.CPS'])['pixels'] for k in ('BIGPLAN', 'MAPPLAN')]
    array('Picture', 'credit_planets[2]', [picture(p, 320, 200) for p in planets])
    # credits_load (3290:0A8B) stops at 11 even though the archive has 15.
    portraits = [fmt.decode_shp(data[f'CREDIT{i}.SHP'])[0] for i in range(1, 12)]
    fmt.need(all((p['width'], p['height']) == (182, 110) for p in portraits), 'credit dimensions')
    array('Picture', 'credit_pictures[11]', map(shape, portraits))
    pictures = {name+'.WSA': movie(name) for name in REPORTS}
    array('Picture', 'reports[16]', pictures.values())
    array('HelpBook', 'help_books[3]', [help_book(data, h, save, pictures, movie) for h in HOUSES])
    array('char *const', 'report_files[16]', [json.dumps(name+'.WSA') for name in REPORTS])
    shots=[record(movie('WESTWOOD'), 'LOGO_FADE + LOGO_MUSIC_TICKS')]
    for name,ticks in [('AND','2 * AND_FADE_TICKS + 60'),('VIRGIN','2 * PICTURE_FADE + 180')]:
        image=fmt.decode_cps(data[name+'.CPS'])
        pal(name.lower(),image['palette'])
        shots.append(record(picture(image['pixels'],320,200),ticks))
    titles=(ROOT/'scenes/titles.c').read_text()
    for name,duration,steps,flags in re.findall(r'\{"(\w*)", (\d+), (\d+), ([^}]+)\}',table(titles,'intro_scenes[]')):
        if duration=='0':
            break
        # sequence_run holds each final picture another 30 ticks.
        shots.append(record(movie(name) if name else '{0}', int(duration)*6+30))
    fmt.need(len(shots)==25,'intro shot count')
    array('Shot','shots[]',shots)
    lines.append('const int shot_count=sizeof shots/sizeof *shots;')
    texts=strings(data['INTRO.ENG'],'intro')
    fmt.need(len(texts)==39 and all(len(line)<256 and line.count(b'\r')<=1
             and all(32<=c<=126 or c==13 for c in line) for line in texts[20:38]), 'ending captions')
    array('char *const', 'ending_text[18]', map(quote, texts[20:38]))
    fmt.need(all(len(line) < 256 and line.count(b'\r') <= 1 and
                 all(32 <= ch <= 126 or ch == 13 for ch in line) for line in texts[:20]),
             'opening captions')
    array('char *const', 'opening_text[20]', map(quote, texts[:20]))
    lines.append('const int caption_count=sizeof opening_text/sizeof *opening_text;')
    # Resolve DOS voice filenames and priorities. OK.VOC is absent in
    # the supplied distribution. Store shared PCM only once.
    files = table((ROOT/'sound/audio.c').read_text(), 'audio_voice_files[VOICE_FILES]')
    names = re.findall(r'\{"([^"]+)",\s*(\d+)\}', files)
    fmt.need(len(names) == 132, 'voice table length')
    pcm = {}

    def sample(name):
        if name == 'OK.VOC':
            return '{0}'
        if name not in pcm:
            clip = fmt.decode_voc(data[name])
            pcm[name] = record(save(clip['samples']),len(clip['samples']),clip['rate'])
        return pcm[name]

    array('Sample', 'house_names[3]', [sample(n+'.VOC') for n in ('MATRE','MORDOS','MHARK')])
    array('Sample','voice_samples[3][132]', [
        record(*(sample(name.lstrip('+-?/').replace('%c',letter)) for name,_ in names))
        for letter in 'AOH'])
    # Preserve the interpolation and direction tables directly from the recovered files.
    globals_c=(ROOT/'game/globals.c').read_text()
    init=(ROOT/'game/gameinit.c').read_text()
    array('int8_t','directions[2][256]',[record(table(globals_c,'random_move_'+axis+'_direction[256]')) for axis in 'xy'])
    array('int8_t','offsets[21]',[table(init,'map_height_offsets[')])
    array('int','midpoints[42][4]',[table(init,'map_height_midpoints[')])
    lines.append(f'const uint32_t pack_size={len(blob)}, pack_crc={zlib.crc32(blob)}u;')
    Path('campaign.dat').write_bytes(blob)
    Path('campaign.c').write_text('\n'.join(lines)+'\n',encoding='ascii')


if __name__=='__main__':
    folder = Path(sys.argv[1])
    if len(sys.argv) in (4, 5) and sys.argv[2] == '--test-scenario':
        resources = archive(folder, 'ENGLISH.PAK', DIGESTS['ENGLISH'])
        source = '#include "classic/classic.h"\n'
        for name, path in zip(('test_scenario', 'edge_scenario'), sys.argv[3:]):
            resources['SCENA001.INI'] = Path(path).read_bytes()
            source += f'const Mission {name} = ' + mission(resources, 'Atreides') + ';\n'
        Path('test_scenario.c').write_text(source, encoding='ascii')
    else:
        generate(folder)
