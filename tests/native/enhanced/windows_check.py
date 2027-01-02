#!/usr/bin/env python3
"""Enhanced on Windows x64, from WSL.

  python3 tests/native/enhanced/windows_check.py --linux BUILD [--install DIR]

BUILD is a folder of cmake with the targets of Enhanced built here; the
translated C is taken from it too, because MSYS2 has no pycparser. Builds the
same with the UCRT64 tools of MSYS2 (DUNE2_MSYS2, else /mnt/c/msys64) in a new
folder of the Windows TEMP, which is removed at the end. There, without a
window:
  - the checks of the rules, the economy, the travel times, the fights, the
    computer opponent, the sounds and the mouse pass;
  - saved matches have the same bytes as on Linux, and the music the same samples;
  - a match and its picture after 14 minutes, and one of 40 minutes, are those of Linux;
  - a hidden window shows that picture too.
--install DIR keeps the program there. It has nothing of the game in it.
Ends with 77 where there is no MSYS2 or no game."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / 'tests/native'), str(ROOT / 'tests/native/dos')]
import original_data_check as original_data  # noqa: E402
import windows_check as windows  # noqa: E402
import with_game  # noqa: E402

BUILD = r'''here=$(cygpath -m "$PWD")
cmake -S tree/src/native -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "-DCLASSIC100_TRANSLATED=$here/translated-v100" "-DCLASSIC107_TRANSLATED=$here/translated-v107"
cmake --build build --target enhanced enhanced_rules_checks enhanced_view_checks \
    enhanced_travel_checks enhanced_economy_checks enhanced_combat_checks enhanced_special_checks enhanced_air_checks enhanced_fog_checks enhanced_capture_checks enhanced_worm_checks enhanced_team_checks enhanced_maps_checks enhanced_computer_checks \
    enhanced_sounds_checks enhanced_saving_checks enhanced_pause_checks enhanced_music_checks
mkdir -p program
strip -o program/enhanced.exe build/enhanced.exe
cp build/enhanced_*_checks.exe program/
ldd build/enhanced.exe | awk '$3 ~ /^\/ucrt64\// {print $3}' | while read -r dll; do cp "$dll" program/; done
'''
MATCH = '--match', 5, 96, 3, 40
PICTURE = ['--map', '5', '--watch', '--ticks', '50000', '--size', '1920x1080', '--picture']


def run(*command, cwd=None):
    done = subprocess.run([str(word) for word in command], cwd=cwd, capture_output=True, text=True, timeout=300)
    return done.returncode, (done.stdout + done.stderr).replace('\r', '')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--linux', type=Path, required=True)
    parser.add_argument('--install', type=Path)
    options = parser.parse_args()
    game = with_game.folder()
    if not game:
        return 77
    if not (windows.MSYS2 / 'ucrt64/bin/gcc.exe').is_file():
        print('NOT RUN: no UCRT64 tools of MSYS2 in %s' % windows.MSYS2)
        return 77
    stage = Path(tempfile.mkdtemp(prefix='dune2-enhanced-', dir=windows.windows_temp()))
    try:
        names = original_data.cloned() + original_data.cloned('tests/native/enhanced', 'tests/native/store.c',
                                                              'tests/native/menu.c')
        windows.send(stage, {**{'tree/' + name: ROOT / name for name in names},
                             **{'translated-' + v: options.linux / ('translated-' + v) for v in ('v100', 'v107')}})
        shutil.copytree(game, stage / 'game')
        (stage / 'build.sh').write_text(windows.UNPACK + BUILD)
        built = subprocess.run([windows.MSYS2 / 'usr/bin/bash.exe', '-l', './build.sh'], cwd=stage,
                               capture_output=True, text=True, errors='replace',
                               env=dict(os.environ, MSYSTEM='UCRT64', CHERE_INVOKING='1',
                                        WSLENV='MSYSTEM:CHERE_INVOKING'))
        if built.returncode:
            sys.exit('FAIL: the Windows build\n' + (built.stdout + built.stderr)[-4000:])
        print('warnings of the compiler: %d' % (built.stdout + built.stderr).count('warning:'))
        there, here, apart = stage / 'program', options.linux, stage / 'apart'
        apart.mkdir()
        with ThreadPoolExecutor() as pool:
            jobs = {'travel': pool.submit(run, there / 'enhanced_travel_checks.exe'),
                    'economy': pool.submit(run, there / 'enhanced_economy_checks.exe'),
                    'special': pool.submit(run, there / 'enhanced_special_checks.exe'),
                    'fog': pool.submit(run, there / 'enhanced_fog_checks.exe'),
                    'capture': pool.submit(run, there / 'enhanced_capture_checks.exe'),
                    'worm': pool.submit(run, there / 'enhanced_worm_checks.exe'),
                    'worm here': pool.submit(run, here / 'enhanced_worm_checks'),
                    'team': pool.submit(run, there / 'enhanced_team_checks.exe'),
                    'maps': pool.submit(run, there / 'enhanced_maps_checks.exe'),
                    'maps here': pool.submit(run, here / 'enhanced_maps_checks'),
                    'team here': pool.submit(run, here / 'enhanced_team_checks'),
                    'air': pool.submit(run, there / 'enhanced_air_checks.exe'),
                    'air here': pool.submit(run, here / 'enhanced_air_checks'),
                    'combat': pool.submit(run, there / 'enhanced_combat_checks.exe'),
                    'computer': pool.submit(run, there / 'enhanced_computer_checks.exe'),
                    'match': pool.submit(run, there / 'enhanced_computer_checks.exe', *MATCH),
                    'match here': pool.submit(run, here / 'enhanced_computer_checks', *MATCH),
                    'rules': pool.submit(run, there / 'enhanced_rules_checks.exe'),
                    'crossing': pool.submit(run, there / 'enhanced_rules_checks.exe', 1234),
                    'crossing here': pool.submit(run, here / 'enhanced_rules_checks', 1234),
                    'view': pool.submit(run, there / 'enhanced_view_checks.exe', '../game', cwd=there),
                    'sounds': pool.submit(run, there / 'enhanced_sounds_checks.exe', '../game', cwd=there),
                    'saving': pool.submit(run, there / 'enhanced_saving_checks.exe', cwd=stage),
                    'pause': pool.submit(run, there / 'enhanced_pause_checks.exe', cwd=stage),
                    'music': pool.submit(run, there / 'enhanced_music_checks.exe', '../game', cwd=there),
                    'music here': pool.submit(run, here / 'enhanced_music_checks', game),
                    'saving here': pool.submit(run, (here / 'enhanced_saving_checks').resolve(), cwd=apart),
                    'window': pool.submit(run, there / 'enhanced.exe', '--game', '../game', '--map', 1234, '--try',
                                          cwd=there),
                    'picture': pool.submit(run, there / 'enhanced.exe', '--game', '../game', *PICTURE, '../there.ppm',
                                           cwd=there),
                    'picture here': pool.submit(run, here / 'enhanced', '--game', game, *PICTURE, stage / 'here.ppm')}
            results = {name: job.result() for name, job in jobs.items()}
        good = True
        for name, (status, text) in results.items():
            if status:
                good = False
                print('FAIL: %s: exit %d\n%s' % (name, status, text[-1500:]))
        for name in ('crossing', 'match', 'air', 'worm', 'team', 'maps', 'picture', 'saving', 'music'):
            if results[name] != results[name + ' here']:
                good = False
                print('FAIL: %s: Windows\n%sLinux\n%s' % (name, results[name][1], results[name + ' here'][1]))
        if good and (stage / 'there.ppm').read_bytes() != (stage / 'here.ppm').read_bytes():
            good = False
            print('FAIL: the pictures differ')
        print(results['picture'][1].strip() + '\n' + results['window'][1].strip())
        if options.install:
            options.install.mkdir(parents=True, exist_ok=True)
            for file in there.iterdir():
                if '_checks' not in file.name:
                    shutil.copy(file, options.install)
            print('installed: ' + ' '.join(sorted(p.name for p in options.install.iterdir())))
        print('PASS' if good else 'FAIL')
        return not good
    finally:
        shutil.rmtree(stage, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
