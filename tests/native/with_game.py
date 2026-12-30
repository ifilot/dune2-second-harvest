"""Run a test that reads the game.

  with_game.py PROGRAM ARGUMENT...

The folder is DUNE2_GAME, else binaries/game-v1.0. It is given to the test as
DUNE2_GAME, and in place of an argument {game}. Ends with 77, for "not run",
without a folder of v1.0. A folder of v1.07 is given as DUNE2_GAME_V107, where
that or build/dune2/v107-files/game is one."""
import hashlib
import os
import subprocess
import sys
from pathlib import Path

# Of DUNE.PAK of v1.0. The program checks every file (app/store.c).
DUNE = 'aa70446f4bc4f82675bc94a5f2706140c641d9e14afbcf7ad2a16b63746dc5c4'


def folder():
    """The folder of v1.0, or None."""
    game = Path(os.environ.get('DUNE2_GAME') or Path(__file__).resolve().parents[2] / 'binaries/game-v1.0')
    archive = game / 'DUNE.PAK'
    if archive.is_file() and hashlib.sha256(archive.read_bytes()).hexdigest() == DUNE:
        return game.resolve()
    print('NOT RUN: no files of v1.0 in %s' % game)
    return None


if __name__ == '__main__':
    game = folder()
    if not game:
        sys.exit(77)
    command = [str(game) if word == '{game}' else word for word in sys.argv[1:]]
    newer = Path(os.environ.get('DUNE2_GAME_V107') or Path(__file__).resolve().parents[2] / 'build/dune2/v107-files/game')
    environment = dict(os.environ, DUNE2_GAME=str(game))
    if (newer / 'DUNE.PAK').is_file():
        environment['DUNE2_GAME_V107'] = str(newer.resolve())
    sys.exit(subprocess.run(command, env=environment).returncode)
