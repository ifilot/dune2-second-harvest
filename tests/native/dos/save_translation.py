"""The translator's C of src/dune2 with adaptations.json, for the checks that
build some of its files for the host (save_*_check.py, wsa_translated_check).

DUNE2_SAVE_VERSION=v107 runs save_chunks_check, save_program_check and
save_dos_check for v1.07: its sources and adaptations, the library built with
DUNE2_V107, the game folder build/dune2/v107-files/game and the original
build/original/v107 (make original)."""
import os
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import adaptations_check as adaptations  # noqa: E402
from adaptations_check import HOST, ROOT  # noqa: E402

V107 = os.environ.get('DUNE2_SAVE_VERSION') == 'v107'
VERSION = 'v107' if V107 else 'v100'
GAME = ROOT / ('build/dune2/v107-files/game' if V107 else 'binaries/game-v1.0')
CMAKE_OPTIONS = ['-DDUNE2_V107=ON'] if V107 else []
DEFINES = ['-DDUNE2_V107'] if V107 else []
WORK = Path(os.environ.get('DUNE2_PORT_BUILD',
                           ROOT / ('build/dune2/save-v107' if V107 else 'build/dune2/save')))


def translate():
    """The translated tree; ends with status 77 without a translator."""
    adaptations.WORK = (WORK / 'translation').resolve()
    if V107:
        import v107_tree
        tree = v107_tree.prepare(adaptations.translator())
        status, totals, text = v107_tree.translate(tree)
        if status or totals.get('errors') or totals.get('compile_failed'):
            adaptations.failures.append(text[-2000:])
            print(text[-2000:])
    else:
        tree = adaptations.prepare(adaptations.translator())
        adaptations.check_translation(tree, adaptations.config())
    if adaptations.failures:
        sys.exit('FAIL: translation')
    return tree


def compile_translated(tree, name, out, *defines):
    """One translated file as an object with position independent code."""
    subprocess.run(['gcc', '-std=c17', '-fsigned-char', '-fno-strict-aliasing', '-fwrapv',
                    '-fPIC', '-O1', '-w', *defines, '-I', str(tree / 'build/port/v100/include'),
                    '-I', str(tree / 'src/native/dos/include'), '-c',
                    str(tree / 'build/port/v100' / name), '-o', str(out)], check=True)
    return out


def run(*command, **options):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True,
                          errors='replace', **options)
    if done.returncode:
        sys.exit('FAIL: %s\n%s' % (' '.join(map(str, command))[:300],
                                   (done.stdout + done.stderr)[-3000:]))
    return done.stdout


def shared_program(tree, name, harness, wraps=(), *defines):
    """The whole program (translated C and library) as a shared object, with
    the C text `harness` linked in and the calls of `wraps` from other
    objects going to __wrap_name there."""
    out = WORK / 'pic'
    run('cmake', '-S', HOST, '-B', out, '-G', 'Ninja', '-DCMAKE_POSITION_INDEPENDENT_CODE=ON',
        '-DDUNE2_TRANSLATED=%s' % (tree / 'build/port/v100'),
        '-DDUNE2_LOWER_INCLUDE=%s' % (tree / 'src/native/dos/include'), *CMAKE_OPTIONS)
    run('cmake', '--build', out, '--target', 'dune2')
    link = run('ninja', '-C', out, '-t', 'commands', 'dune2').strip().split('\n')[-1]
    link = link.removeprefix(': && ').removesuffix(' && :')
    (out / (name + '.c')).write_text(harness)
    run('gcc', '-std=c17', '-fPIC', '-O1', *defines, '-c', out / (name + '.c'), '-o',
        out / (name + '.o'))
    assert ' -o dune2 ' in link
    extra = ''.join(' -Wl,--wrap=%s' % w for w in wraps)
    link = link.replace(' -o dune2 ', ' -shared -o %s.so %s.o%s ' % (name, name, extra))
    run('sh', '-c', link, cwd=out)
    return out / (name + '.so')
