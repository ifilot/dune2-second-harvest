#!/usr/bin/env python3
"""A folder of v1.07 serves the launcher as a folder of v1.0 does.

  python3 tests/native/dos/store_folder_check.py

Takes the launcher from builds.py and plays the same session from a
linked folder of v1.0 and from one of v1.07, with the engines classic100 and
classic107: from either folder every frame and every file written is the same.
So classic100 from the v1.07 folder, whose files the built-in patch makes, is
classic100 from the v1.0 folder, and classic107 stays what it was. The session
starts a campaign, plays into the first mission and saves the game.
Also: a folder of v1.07 with an archive changed starts no engine and names it.
Rejection: the comparison sees that the two versions draw and save otherwise.
The bytes of every file are compared by tests/native/store_check.py.
Ends with 77 without the folder of v1.07 (make original).
"""
import shutil
import sys

sys.dont_write_bytecode = True
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import save_dos_check  # noqa: E402
from adaptations_check import check, failures  # noqa: E402

GAMES = {'v1.0': launcher.GAME, 'v1.07': launcher.GAME107}


def session(exe, version, engine):
    """(frames, {file written: digest}) of the two scripts."""
    def run(name, script):
        place = launcher.WORK / ('run-%s-%s-%s' % (name, engine, version))
        status, drawn, text = launcher.play(exe, place, script, '--game', GAMES[version], '--engine', engine)
        check(status == 0, '%s %s from %s: exit %d\n%s' % (name, engine, version, status, text[-800:]))
        return drawn, {'%s/%s' % (name, k): v for k, v in launcher.digests(place / 'saves' / engine).items()}

    play, save = builds.together(lambda: run('play', launcher.SCRIPT),
                                 lambda: run('save', save_dos_check.START + save_dos_check.SAVE))
    return play[0] + save[0], {**play[1], **save[1]}


def main():
    for game in GAMES.values():
        if not (game / 'DUNE.PAK').is_file():
            print('NOT RUN: no game files in %s' % game)
            return 77
    launcher.WORK.mkdir(parents=True, exist_ok=True)
    exe = shutil.copy(builds.launcher() / 'dune2', launcher.WORK / 'dune2')
    cases = [(engine, version) for engine in launcher.ENGINES for version in GAMES]
    played = dict(zip(cases, builds.together(
        *[lambda engine=engine, version=version: session(exe, version, engine) for engine, version in cases])))
    results = {}
    for engine in launcher.ENGINES:
        old, new = (played[engine, version] for version in GAMES)
        results[engine] = old
        check(len(old[0]) >= 8 and 'save/_SAVE000.DAT' in old[1], '%s: %d frames, files %s' % (
            engine, len(old[0]), sorted(old[1])))
        check(old == new, '%s: the folders of v1.0 and v1.07 give other frames or files:\n%s\n%s' % (engine, old, new))
        print('%s: %d frames and %s the same from the folder of v1.0 and of v1.07' % (
            engine, len(old[0]), ', '.join(sorted(old[1]))))
    one, other = results.values()
    check(one[0] != other[0] and one[1]['save/_SAVE000.DAT'] != other[1]['save/_SAVE000.DAT'],
          'rejection: the two versions are not told apart')

    broken = launcher.WORK / 'v107-changed'
    shutil.rmtree(broken, ignore_errors=True)
    shutil.copytree(launcher.GAME107, broken)
    (broken / 'ENGLISH.PAK').chmod(0o644)
    data = bytearray((broken / 'ENGLISH.PAK').read_bytes())
    data[-1] ^= 1
    (broken / 'ENGLISH.PAK').write_bytes(data)
    for engine in launcher.ENGINES:
        status, drawn, text = launcher.play(exe, launcher.WORK / 'run-changed', launcher.VERIFY, '--game', broken,
                                            '--engine', engine)
        check(status != 0 and not drawn and 'ENGLISH.PAK' in text,
              'a changed v1.07 folder starts %s: exit %d\n%s' % (engine, status, text[-500:]))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
