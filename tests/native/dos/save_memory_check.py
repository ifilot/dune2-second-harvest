#!/usr/bin/env python3
"""The memory figures of the running port against those of the DOS program.

  PORT_LOWER=<folder of the translator> python3 tests/native/dos/save_memory_check.py

Both load the same saved game (tests/native/fixtures) from the title menu.
DOS runs in DOSBox and its variables are read from the emulator's memory; the
port prints them from a hook behind load_game. DOS's figures of free memory
depend on where DOS loaded the program (the PSP) and where its memory ends, so
the port's, with the heap from PSP 0800h to A000h, must be DOS's less 16 bytes
for each paragraph that it has fewer:
  memory_conventional        equal (the program's block with the heap)
  memory_total               (+-32)
  memory_initial_capacity    equal (farcoreleft at the first allocation)
The two heaps are walked block by block too. The port's blocks are DOS's, in
DOS's order and size, but for the ones that hold host records:
  the page buffers of graphics_initialize      151 paragraphs more
  the 18 widgets of widget_create              1 paragraph more each
so memory_peak_used is DOS's plus those 169 paragraphs. The last block, a
music bank that is exchanged while the game runs, is not judged.
pool_capacity (the extended memory of the machine) is printed, not judged.
Rejections: a port without the three blocks of Borland's start-up differs in
the figures; one that allocates them in another order differs in the heap.
Needs DOSBox, Xvfb, xdotool and Pillow; without them: NOT RUN.
"""
import os
import re
import shutil
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import save_translation  # noqa: E402
from save_translation import ROOT, run, translate  # noqa: E402
import save_dos_check as dos_side  # noqa: E402

GAME = ROOT / 'binaries/game-v1.0'
PORT_PSP = 0x0800
SCRIPT = 'wait 12\nkey Escape\nwait 6\nclick 137 171\nwait 5\nclick 160 82\nwait 8\nquit\n'
NAMES = ('memory_conventional', 'memory_total', 'memory_initial_capacity', 'memory_peak_used',
         'pool_capacity')
# DS offsets in the v1.0 EXE
OFFSETS = (0x9c, 0xa0, 0x5de2, 0x5dde, 0x9178)
PSP_AT = 0x7b                   # _psp
# Paragraphs from a PSP to the first block of the heap, in DOS and the port.
HEAP_AFTER_PSP = 0x3d63
# (DOS, port) size of the blocks that may differ, and how many of them
HOST_BLOCKS = {(14548, 14683): 1, (5, 6): 18}
DGROUP_IMAGE = 0x332f           # DGROUP's segment in the load module
HOOK = r'''#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
void __real_load_game(uint8_t *name);
void *__real_dos_farmalloc(uint32_t size);
extern int32_t memory_total, memory_conventional;
extern uint32_t memory_initial_capacity, memory_peak_used, pool_capacity;
void *__wrap_dos_farmalloc(uint32_t size) {
    static int calls;
    static const uint32_t other_order[3] = {28, 512, 18704};
    if (getenv("NO_STARTUP_BLOCKS") && calls++ < 3) return NULL;
    if (getenv("OTHER_ORDER") && calls < 3) size = other_order[calls++];
    return __real_dos_farmalloc(size);
}
void __wrap_load_game(uint8_t *name) {
    __real_load_game(name);
    printf("memory %d %d %u %u %u\n", memory_conventional, memory_total,
           memory_initial_capacity, memory_peak_used, pool_capacity);
    fflush(stdout);
    extern uint8_t dos_memory[];
    FILE *f = fopen("memory.bin", "wb");
    fwrite(dos_memory, 1, 0x100000, f);
    fclose(f);
}
'''


def build(tree, work):
    host = ROOT / 'src/native/dos'
    run('cmake', '-S', host, '-B', work, '-G', 'Ninja',
        '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
        '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'))
    run('cmake', '--build', work, '--target', 'dune2')
    (work / 'hook.c').write_text(HOOK)
    run('gcc', '-std=c17', '-O1', '-c', work / 'hook.c', '-o', work / 'hook.o')
    link = run('ninja', '-C', work, '-t', 'commands', 'dune2').strip().split('\n')[-1]
    link = link.removeprefix(': && ').removesuffix(' && :')
    link = link.replace(' -o dune2 ', ' hook.o -Wl,--wrap=load_game -Wl,--wrap=dos_farmalloc -o dune2_memory ')
    run('sh', '-c', link, cwd=work)
    return work / 'dune2_memory'


def blocks(memory, first):
    """(paragraphs, in use) of the blocks of a far heap from segment first."""
    def word(segment, at):
        return struct.unpack_from('<H', memory, segment * 16 + at)[0]
    out, segment = [], first
    while True:
        size = word(segment, 0)
        if not size or segment + size > 0xa000:
            return out
        out.append((size, word(segment, 2) != 0 or segment == first))
        after = segment + size
        if after >= 0xa000 or (word(after, 2) != segment and word(after, 8) != segment):
            return out
        segment = after


def heap_differences(dos, port):
    """What differs between the two block lists beyond HOST_BLOCKS."""
    if len(dos) != len(port):
        return ['%d blocks in DOS, %d in the port' % (len(dos), len(port))]
    out, seen = [], dict.fromkeys(HOST_BLOCKS, 0)
    for i, (a, b) in enumerate(zip(dos[:-1], port[:-1])):
        if a == b:
            continue
        sizes = (a[0], b[0])
        if a[1] == b[1] and sizes in seen:
            seen[sizes] += 1
        else:
            out.append('block %d: DOS %d, port %d paragraphs' % (i, a[0], b[0]))
    out += ['%d blocks of %d/%d paragraphs, not %d' % (seen[k], *k, n)
            for k, n in HOST_BLOCKS.items() if seen[k] != n]
    return out


def port_figures(program, save, work, **extra):
    place = work / 'play'
    shutil.rmtree(place, ignore_errors=True)
    (place / 'saves').mkdir(parents=True)
    shutil.copy(save, place / 'saves/_SAVE000.DAT')
    (place / 'script.txt').write_text(SCRIPT)
    done = run(program, '--headless', '--virtual-clock', '--script', 'script.txt', '--saves', 'saves',
               work / 'game', cwd=place, timeout=300, env=dict(os.environ, **extra))
    found = re.search(r'^memory (.*)$', done, re.M)
    if not found:
        sys.exit('FAIL: the port printed no figures\n' + done[-2000:])
    return dict(zip(NAMES, map(int, found.group(1).split())))


def dos_figures(save, work):
    """(figures, PSP, end of memory, heap blocks) read from DOSBox while the loaded mission runs."""
    import dune2_play_session as session
    import dune2_version
    version = dune2_version.get('v100')
    out = work / 'dos'
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir()
    dos = session.Session(version.reference_path(), GAME, out, shutil.which('dosbox'),
                          '/usr/lib/x86_64-linux-gnu', files={'_SAVE000.DAT': save.read_bytes()},
                          clock='1992-12-01 12:00:00', version=version)
    dos.passes = None
    try:
        dos.start()
        for action in dos_side.DOS_LOAD:
            dos.act(action)
        found = []
        for process in dos.procs:
            try:
                maps = Path('/proc/%d/maps' % process.pid).read_text().split('\n')
                memory = open('/proc/%d/mem' % process.pid, 'rb', 0)
            except OSError:
                continue
            for line in maps:
                fields = line.split()
                if len(fields) < 2 or not fields[1].startswith('rw'):
                    continue
                first, end = (int(v, 16) for v in fields[0].split('-'))
                if end - first < 16 << 20:      # the machine has 16 MB
                    continue
                memory.seek(first)
                data = memory.read(end - first)
                for match in re.finditer(rb'\0{4}Borland C\+\+ - Copyright 1991', data):
                    values = [struct.unpack_from('<I', data, match.start() + o)[0] for o in OFFSETS]
                    if values[1] > 100000:
                        found.append((dict(zip(NAMES, values)), data, match.start()))
    finally:
        dos.stop()
    if not found:
        sys.exit('FAIL: the data segment was not found in DOSBox')
    figures, data, at = found[0]
    psp = struct.unpack_from('<H', data, at + PSP_AT)[0]
    # PSP:0002 holds the end of the program's memory; the PSP lies 16
    # paragraphs and the DGROUP's segment in the image in front of DGROUP
    top = struct.unpack_from('<H', data, at - (DGROUP_IMAGE + 0x10) * 16 + 2)[0]
    base = at - (psp + 0x10 + DGROUP_IMAGE) * 16
    return figures, psp, top, blocks(data[base:base + 0x100000], psp + HEAP_AFTER_PSP)


def port_blocks(work):
    return blocks((work / 'play/memory.bin').read_bytes(), PORT_PSP + HEAP_AFTER_PSP)


def differences(dos, psp, top, port):
    # the port's heap ends at A000h
    short = (PORT_PSP - psp - (0xa000 - top)) * 16
    out = []
    if port['memory_conventional'] != dos['memory_conventional']:
        out.append('memory_conventional')
    if abs(port['memory_total'] - (dos['memory_total'] - short)) > 32:
        out.append('memory_total')
    if port['memory_initial_capacity'] != dos['memory_initial_capacity'] - short:
        out.append('memory_initial_capacity')
    return out


def main():
    needed = [name for name in ('dosbox', 'Xvfb', 'xdotool') if not shutil.which(name)]
    if needed or not (GAME / 'DUNE.PAK').is_file() or not (GAME / 'DUNE2.EXE').is_file():
        print('NOT RUN: %s' % (', '.join(needed) or 'no game files in %s' % GAME))
        return 77
    tree = translate()
    work = save_translation.WORK / 'memory'
    program = build(tree, work / 'b')
    shutil.rmtree(work / 'game', ignore_errors=True)
    shutil.copytree(GAME, work / 'game')
    save = ROOT / 'tests/native/fixtures/collapse-02.dat'
    port = port_figures(program, save, work)
    heap = port_blocks(work)
    dos, psp, top, dos_heap = dos_figures(save, work)
    print('DOS (PSP %04Xh, memory to %04Xh): %s' % (psp, top, ', '.join('%s %d' % i for i in dos.items())))
    print('port (PSP %04Xh): %s' % (PORT_PSP, ', '.join('%s %d' % i for i in port.items())))
    wrong = differences(dos, psp, top, port)
    print('the three judged figures agree' if not wrong else 'FAILED: ' + ', '.join(wrong))
    heap_wrong = heap_differences(dos_heap, heap)
    host = sum((port_size - dos_size) * n for (dos_size, port_size), n in HOST_BLOCKS.items())
    if port['memory_peak_used'] != dos['memory_peak_used'] + 16 * host:
        heap_wrong.append('memory_peak_used')
    print('heap: %d blocks in DOS, %d in the port; %s' % (len(dos_heap), len(heap),
          'FAILED: ' + '; '.join(heap_wrong) if heap_wrong else
          "DOS's but for the host records, memory_peak_used DOS's plus %d bytes" % (16 * host)))
    wrong += heap_wrong
    port_figures(program, save, work, OTHER_ORDER='1')
    reordered = heap_differences(dos_heap, port_blocks(work))
    print('rejection: the start-up blocks in another order: %s'
          % (reordered[0] if reordered else 'NOTHING differs'))
    without = differences(dos, psp, top, port_figures(program, save, work, NO_STARTUP_BLOCKS='1'))
    print('rejection: without the start-up blocks %s'
          % (', '.join(without) + ' differ' if without else 'NOTHING differs'))
    return 1 if wrong or not without or not reordered else 0


if __name__ == '__main__':
    sys.exit(main())
