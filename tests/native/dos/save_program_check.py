#!/usr/bin/env python3
"""Saved games of the DOS program in the running port: load from the title
menu, save again at once, and compare the new file byte for byte with what the
original's routines make of the same file.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/save_program_check.py [SAVE.DAT...]

The port is the whole program with one hook: load_game is followed by
save_game. Before load_map the hook also writes out what the original needs
and this check cannot load itself: the generated map and the image table.
The judge is the original's load_info .. load_teams, finish_load and save_*
run by emulation (save_chunks_check.py) from that map and the same file. Its
map generation is stubbed, so the generated map itself is the port's, and so
are its images. Only the NAME chunk is not compared: the label is the hook's.
Without arguments the saves are tests/native/fixtures (written by DOS).
Rejection: a judge that leaves out finish_load differs.
"""
import ctypes as C
import random
import shutil
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import save_translation  # noqa: E402
from save_translation import CMAKE_OPTIONS, GAME, ROOT, V107, run, translate  # noqa: E402
from savegame_check import chunks  # noqa: E402
import save_chunks_check as parts  # noqa: E402

SCRIPT = 'wait 12\nkey Escape\nwait 6\nclick 137 171\nwait 5\nclick 160 82\nwait 3\nquit\n'
HOOK = r'''#include <stdint.h>
#include <stdio.h>
void __real_load_game(uint8_t *name);
void __real_load_map(uint8_t *input, uint16_t left);
void save_game(uint8_t *name, uint8_t *label);
extern uint8_t *map_records, *stamp_images;
extern uint8_t ground_images[8192];
extern uint16_t fog_image;
void __wrap_load_map(uint8_t *input, uint16_t left) {
    FILE *out = fopen("loaded.bin", "wb");
    if (out) {
        fwrite(map_records, 1, 16384, out);
        fwrite(ground_images, 1, 8192, out);
        fwrite(stamp_images, 1, 4096, out);
        fwrite(&fog_image, 1, 2, out);
        fclose(out);
    }
    __real_load_map(input, left);
}
void __wrap_load_game(uint8_t *name) {
    __real_load_game(name);
    save_game((uint8_t *)"_SAVE001.DAT", (uint8_t *)"again");
}
'''


def build(tree):
    """The whole program with HOOK linked around load_game and load_map."""
    work = save_translation.WORK / 'resave'
    host = ROOT / 'src/native/dos'
    run('cmake', '-S', host, '-B', work, '-G', 'Ninja',
        '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
        '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'), *CMAKE_OPTIONS)
    run('cmake', '--build', work, '--target', 'dune2')
    (work / 'hook.c').write_text(HOOK)
    run('gcc', '-std=c17', '-O1', '-c', work / 'hook.c', '-o', work / 'hook.o')
    link = run('ninja', '-C', work, '-t', 'commands', 'dune2').strip().split('\n')[-1]
    link = link.removeprefix(': && ').removesuffix(' && :')
    link = link.replace(' -o dune2 ', ' hook.o -Wl,--wrap=load_game -Wl,--wrap=load_map -o dune2_resave ')
    run('sh', '-c', link, cwd=work)
    return work / 'dune2_resave'


def port_resave(program, save, place):
    shutil.rmtree(place, ignore_errors=True)
    (place / 'saves').mkdir(parents=True)
    shutil.copy(save, place / 'saves/_SAVE000.DAT')
    (place / 'script.txt').write_text(SCRIPT)
    run(program, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves',
        save_translation.WORK / 'game', cwd=place, timeout=300)
    again = place / 'saves/_SAVE001.DAT'
    if not again.is_file():
        sys.exit('FAIL: %s: the port did not load and save' % save.name)
    return chunks(again.read_bytes()), (place / 'loaded.bin').read_bytes()


def order_table(name):
    """The ORDR words of a program script in DUNE.PAK, in the machine's byte
    order."""
    pak = (GAME / 'DUNE.PAK').read_bytes()
    entries, at = [], 0
    while struct.unpack_from('<I', pak, at)[0]:
        end = pak.index(0, at + 4)
        entries.append((pak[at + 4:end].decode(), struct.unpack_from('<I', pak, at)[0]))
        at = end + 1
    entries.append(('', len(pak)))
    start, stop = next((entries[i][1], entries[i + 1][1])
                       for i, (found, _) in enumerate(entries) if found == name)
    data = pak[start:stop]
    at = data.index(b'ORDR')
    size = struct.unpack_from('>I', data, at + 4)[0]
    return struct.pack('<%dH' % (size // 2), *struct.unpack_from('>%dH' % (size // 2), data, at + 8))


def original(library, sizes, save, loaded, finish=True):
    pair = parts.Pair(library, sizes, random.Random(save.name))
    if V107:    # finish_load starts the structures' scripts at these places
        pair.fill(parts.SCRIPTS['build_script'] * 16 + parts.ORDER_AT, order_table('BUILD.EMC'))
    tiles, ground, images, fog = (loaded[:16384], loaded[16384:24576],
                                  loaded[24576:28672], loaded[28672:])
    pair.fill(parts.MAP * 16, tiles)
    pair.set('ground_images', ground)
    pair.fill(parts.STAMPS * 16, images)
    pair.set('fog_image', fog)
    pair.load(chunks(save.read_bytes()))
    if finish:
        pair.m.call('_finish_load', limit=400_000_000)
        pair.lib.finish_load()
    return pair.save()


def differences(wanted, got):
    out = []
    for tag, _ in parts.SAVES:
        a, b = wanted.get(tag, b''), got.get(tag, b'')
        if a != b:
            at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            out.append('%s from byte %d (%d and %d bytes)' % (tag.decode().strip(), at, len(a), len(b)))
    return out


def main():
    if not (GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: no game files in %s' % GAME)
        return 77
    tree = translate()
    saves = [Path(p) for p in sys.argv[1:]] or sorted(parts.FIXTURES.glob('*.dat'))
    library = parts.shared_program(tree, 'chunks', parts.HARNESS, parts.WRAPS)
    sizes = parts.symbol_sizes(library)
    program = build(tree)
    shutil.rmtree(save_translation.WORK / 'game', ignore_errors=True)
    shutil.copytree(GAME, save_translation.WORK / 'game')
    failed, rejected = False, 0
    for save in saves:
        got, loaded = port_resave(program, save, save_translation.WORK / 'play')
        wrong = differences(original(library, sizes, save, loaded), got)
        failed |= bool(wrong)
        print('%s: %s' % (save.name, 'FAILED: ' + ', '.join(wrong) if wrong else
                          'the port\'s new file is the original\'s, %d bytes in 5 or 6 chunks'
                          % sum(len(got.get(t, b'')) for t, _ in parts.SAVES)))
        rejected += bool(differences(original(library, sizes, save, loaded, finish=False), got))
    print('rejection: without finish_load the judge differs for %d of %d saves' % (rejected, len(saves)))
    return 1 if failed or not rejected else 0


if __name__ == '__main__':
    sys.exit(main())
