#!/usr/bin/env python3
"""The sound output of the port: output.c and device.c.

    python3 tests/native/dos/sounddrv_output_check.py

Builds sounddrv_output.c, which compares the renderer with a second one
written there, and runs the two threads on the null device of OpenAL; both
also with the sanitizers of gcc. Then the drivers and output.c together:
music and a voice from the files of the game. No sound hardware is used, and
nothing here compares sound with that of a real machine.
"""
import ctypes as C
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from audiodrv_machine import HERE, ROOT, SOUND, Host, build, game_files

VENDOR = ROOT / 'src/native/vendor/nuked-opl3'
OFFLINE = ('render', 'starve', 'skip', 'full')


def compile_output(folder, name, flags=(), output=SOUND / 'output.c'):
    out = Path(folder) / name
    subprocess.run(['gcc', '-std=gnu17', '-g', '-O1', '-fsigned-char', '-Wall', '-Wextra', '-Werror', *flags,
                    '-I', str(SOUND), '-I', str(ROOT / 'src/native'), '-I', str(ROOT / 'src/native/dos'),
                    '-I', str(VENDOR), str(HERE / 'sounddrv_output.c'), str(output), str(SOUND / 'device.c'),
                    str(ROOT / 'src/native/platform/fm_queue.c'), '-isystem', str(VENDOR), str(VENDOR / 'opl3.c'),
                    '-lopenal', '-lpthread', '-o', str(out)], check=True)
    return out


def run(path, *modes, prefix=()):
    # libopenal.so is not built for the thread sanitizer, which reports its
    # own locking; a report without a frame of that library still counts.
    quiet = Path(path).with_name('suppressions')
    quiet.write_text('race:libopenal.so\n')
    done = subprocess.run([*prefix, str(path), *modes], capture_output=True, text=True, timeout=120,
                          env={**os.environ, 'ALSOFT_DRIVERS': 'null', 'ALSOFT_LOGLEVEL': '0',
                               'TSAN_OPTIONS': 'suppressions=%s' % quiet})
    return done.returncode, done.stdout, done.stderr


def passes(title, path, *modes, prefix=()):
    print(title)
    for mode in modes:      # a process each: the registers start at 0
        code, out, err = run(path, mode, prefix=prefix)
        print(out, end='')
        if code:
            print(err[-3000:])
            raise SystemExit('FAILED: %s, %s, exit %d' % (title, mode, code))


def connected():
    """ALFX.DRV, SBDIG.ADV and output.c: is there sound, and no event lost?"""
    files = game_files()
    host = Host(build('sounddrv-output', output='real'))
    for name in ('ALFX.DRV', 'SBDIG.ADV', 'DUNE1.ADL', 'AFFIRM.VOC'):
        host.file_add(name, files[name])
    lib = host.lib
    lib.output_open.restype = C.c_bool
    assert lib.output_open()
    assert lib.driver_initialize(1, 1, 1) == 1
    frames = C.create_string_buffer(4 * 48000)

    def second():
        """Peak of one second of output."""
        clock, peak = host.at('timer_clock', C.c_uint64), 0
        for _ in range(20):
            end = clock.value + 1193182 // 20
            while clock.value < end:
                lib.timer_interrupt()
            lib.output_render(frames, 2400)
            peak = max(peak, *(abs(v) for v in memoryview(frames).cast('B')[:4 * 2400].cast('h')))
        return peak
    silence = second()
    lib.driver_bank_load_b(b'dune1', None, 0)
    lib.driver_sequence_b_volume(2, 255)
    music = [second() for _ in range(5)]
    lib.driver_stop_b()
    second(), second(), second()
    quiet = second()
    lib.stub_block.restype = C.c_void_p
    voice = C.c_void_p(lib.stub_block(30000, 0))
    lib.driver_sample_load.restype = C.c_void_p
    assert lib.driver_sample_load(b'AFFIRM.VOC', voice, 30000)
    lib.driver_sample_play(voice)
    loud = second()
    lib.driver_shutdown()

    class Stats(C.Structure):
        _fields_ = [('dropped', C.c_uint), ('starved', C.c_uint), ('skipped', C.c_uint)]
    lib.output_stats.restype = Stats
    stats = lib.output_stats()
    print('drivers and output.c together')
    print('  peak: nothing %d, music %s, after its stop %d, voice %d; %d events lost' % (
        silence, music, quiet, loud, stats.dropped))
    assert silence < 16 and quiet < 16 and min(music) > 500 and loud > 5000 and stats.dropped == 0


def rejected(folder, label, old, new, *modes, flags=(), prefix=(), want=1, tries=1):
    text = (SOUND / 'output.c').read_text()
    assert text.count(old) == 1, label
    changed = Path(folder) / 'output.c'
    changed.write_text(text.replace(old, new))
    program = compile_output(folder, 'changed', flags, changed)
    for _ in range(tries):
        code, out, err = run(program, *modes, prefix=prefix)
        if code:
            break
    if code != want:
        raise SystemExit('NOT REJECTED: %s, exit %d' % (label, code))
    print('  rejected: %s (%s)' % (
        label, [n for n in (out if want == 1 else err).splitlines() if n.startswith(('line', 'SUMMARY'))][-1]))


def main():
    with tempfile.TemporaryDirectory(prefix='port-sound-output-') as folder:
        passes('output.c', compile_output(folder, 'plain'), *OFFLINE)
        passes('output.c and device.c, address and undefined',
               compile_output(folder, 'address', ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']),
               'skip', 'full', 'device')
        passes('output.c and device.c, two threads, thread sanitizer',
               compile_output(folder, 'thread', ['-fsanitize=thread']), 'device', prefix=('setarch', '-R'))
        connected()
        print('changed copies')
        rejected(folder, 'an event one frame late', 'if (event) n = frame_of(event->when) - position;',
                 'if (event) n = frame_of(event->when) - position + 1;', 'render')
        rejected(folder, 'a byte held too long', 'sample.phase >= sample.period', 'sample.phase > sample.period',
                 'render')
        rejected(folder, 'time runs on while held', 'atomic_fetch_add(&starved, (unsigned)frames);',
                 'atomic_fetch_add(&starved, (unsigned)frames); position += frames;', 'starve')
        rejected(folder, 'bytes taken without the event', '                           .period = (uint16_t)period}))\n'
                 '        bytes_in = in + count;', '                           .period = (uint16_t)period}) || 1)\n'
                 '        bytes_in = in + count;', 'full')
        rejected(folder, 'an event shown before it is written', 'atomic_store_explicit(&events_in, in + 1, '
                 'memory_order_release);', 'atomic_store_explicit(&events_in, in + 1, memory_order_relaxed);', 'device',
                 flags=['-fsanitize=thread'], prefix=('setarch', '-R'), want=66,
                 tries=20)      # a race is seen only when the threads meet, seldom on a busy host
    print('sounddrv_output_check: passed')


if __name__ == '__main__':
    sys.exit(main())
