#!/usr/bin/env python3
"""The Windows program as a .zip for players, from WSL.

  python3 tools/make_package.py [--output DIR]        (make package)

Builds and checks it with tests/native/dos/windows_launcher_check.py, so that
only a program that passed is packed, adds the licences of everything in it, and
leaves in DIR (build/package)
  dune2-second-harvest-vVERSION-windows-x64.zip
  the same name with .sha256
and the folder that is in the archive. The version is that of
src/native/CMakeLists.txt. It needs what that check needs: MSYS2 with the UCRT64
tools (DUNE2_MSYS2, else /mnt/c/msys64), the game in binaries/, and the Python
modules pycparser, unicorn and capstone.

A library beside the program that is not in LIBRARIES stops it: nothing is
packed without its licence."""
import argparse
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS2 = Path(os.environ.get('DUNE2_MSYS2', '/mnt/c/msys64'))
TEXTS = MSYS2 / 'ucrt64/share/licenses'
OPENAL = '1.25.1'               # the texts in src/native/licenses/openal-soft are of this one
# files: (package of MSYS2, name, licence, folder of the texts, source)
LIBRARIES = {
    ('glfw3.dll',): ('glfw', 'GLFW', 'zlib', TEXTS / 'glfw', 'https://github.com/glfw/glfw/releases/tag/{0}'),
    ('glew32.dll',): ('glew', 'GLEW', 'Modified BSD and MIT', TEXTS / 'glew',
                      'https://github.com/nigels-com/glew/releases/tag/glew-{0}'),
    ('libopenal-1.dll',): ('openal', 'OpenAL Soft', 'LGPL 2 or later; parts BSD, MIT and that of PFFFT',
                           ROOT / 'src/native/licenses/openal-soft',
                           'https://github.com/kcat/openal-soft/archive/refs/tags/{0}.tar.gz'),
    ('libgcc_s_seh-1.dll', 'libstdc++-6.dll'): (
        'gcc-libs', 'GCC runtime libraries', 'GPL 3 or later with the GCC Runtime Library Exception 3.1',
        TEXTS / 'gcc-libs', 'https://ftp.gnu.org/gnu/gcc/gcc-{0}/'),
    ('libwinpthread-1.dll',): ('libwinpthread', 'winpthreads of MinGW-w64', 'MIT and BSD', TEXTS / 'libwinpthread',
                               'https://github.com/mingw-w64/mingw-w64'),
}
# What is in dune2.exe itself.
INSIDE = (
    ('crt', 'MinGW-w64 runtime', 'ZPL 2.1 and others, see the texts', TEXTS / 'crt', 'https://github.com/mingw-w64/mingw-w64'),
    (None, 'Nuked OPL3', 'LGPL 2.1 or later', ROOT / 'src/native/vendor/nuked-opl3',
     'https://github.com/nukeykt/Nuked-OPL3/tree/267ec689abd2792469698a85bec1ebb4d57254ce'),
)


def git(*words):
    return subprocess.run(['git', *words], cwd=ROOT, capture_output=True, text=True, check=True).stdout


def version():
    text = (ROOT / 'src/native/CMakeLists.txt').read_text()
    return re.search(r'^project\(\S+ VERSION (\d+\.\d+\.\d+)', text, re.M).group(1)


def of_msys2(package):
    """The version of an installed package, with the release of MSYS2 behind the dash."""
    for desc in (MSYS2 / 'var/lib/pacman/local').glob('mingw-w64-ucrt-x86_64-%s-*/desc' % package):
        lines = desc.read_text().splitlines()
        if lines[lines.index('%NAME%') + 1] == 'mingw-w64-ucrt-x86_64-' + package:
            return lines[lines.index('%VERSION%') + 1]
    sys.exit('MSYS2 has no package %s' % package)


def ready():
    missing = [name for name in ('pycparser', 'unicorn', 'capstone') if not importlib.util.find_spec(name)]
    if missing:
        sys.exit('This Python lacks %s. One of its own for this repository has them:\n'
                 '  python3 -m venv --system-site-packages .venv\n'
                 '  .venv/bin/pip install pycparser unicorn capstone\n'
                 '  make package PYTHON=.venv/bin/python' % ', '.join(missing))
    # The check builds what git knows.
    new = git('ls-files', '--others', '--exclude-standard', 'src', 'tools').split('\n')[:-1]
    if new:
        sys.exit('git does not know these files, so they would be missing from the build (git add):\n  ' + '\n  '.join(new))
    if git('status', '--porcelain', '--untracked-files=no').strip():
        print('Note: there are changes that are not committed; they are in this package.')


def add_licences(folder):
    """The texts in the folder licenses, and LICENSES.txt about them."""
    beside = {p.name for p in folder.glob('*.dll')}
    known = {name for names in LIBRARIES for name in names}
    if beside != known:
        sys.exit('No licence known for %s; not there: %s' % (sorted(beside - known), sorted(known - beside)))
    (folder / 'LICENSE-Nuked-OPL3.txt').unlink()        # goes with the others
    shutil.copyfile(ROOT / 'LICENSE', folder / 'LICENSE.txt')
    shutil.copyfile(ROOT / 'NOTICE.md', folder / 'NOTICE.txt')
    said = ['The licence of Second Harvest itself is in LICENSE.txt, and what it does not cover in NOTICE.txt.', '',
            'Software of others in this package, not changed by us, and where its source is.',
            'The full texts of the licences are in the folder licenses.', '']
    rows = [(' '.join(names), *row) for names, row in LIBRARIES.items()] + [('in dune2.exe', *row) for row in INSIDE]
    for where, package, name, licence, texts, source in rows:
        full = of_msys2(package) if package else ''
        number = full.rpartition('-')[0]
        if package == 'openal' and number != OPENAL:
            sys.exit('MSYS2 has OpenAL Soft %s, but the licence texts here are of %s: compare them with its source, '
                     'then change OPENAL in %s' % (number, OPENAL, Path(__file__).name))
        to = folder / 'licenses' / name.replace(' ', '-')
        to.mkdir(parents=True)
        files = [p for p in sorted(texts.iterdir()) if p.is_file() and re.match('COPYING|LICENSE|BSD|README$', p.name)]
        if not files:
            sys.exit('no licence text in %s' % texts)
        for path in files:
            shutil.copyfile(path, to / (path.name if path.suffix == '.txt' else path.name + '.txt'))
        said += [('%s %s' % (name, full)).rstrip(), '  file:    ' + where, '  licence: ' + licence,
                 '  source:  ' + source.format(number), '']
    said += ['The libraries are the builds of MSYS2, https://packages.msys2.org. Its recipes, with the small',
             'changes it makes, are at https://github.com/msys2/MINGW-packages. You may put other versions of them in their place.', '']
    (folder / 'LICENSES.txt').write_text('\n'.join(said), newline='\r\n')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, default=ROOT / 'build/package')
    output = parser.parse_args().output.resolve()
    ready()
    number = version()
    name = 'dune2-second-harvest-v%s-windows-x64' % number
    folder, archive = output / name, output / (name + '.zip')
    output.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(folder, ignore_errors=True)           # of an earlier run
    print('Building and checking %s; this takes some minutes.' % name, flush=True)
    done = subprocess.run([sys.executable, ROOT / 'tests/native/dos/windows_launcher_check.py', '--install', folder])
    if done.returncode or not (folder / 'dune2.exe').is_file():
        sys.exit('Nothing was packed: the check ended with %d' % done.returncode)
    said = subprocess.run([folder / 'dune2.exe', '--version'], capture_output=True, text=True).stdout.strip()
    if not said.endswith(' ' + number):
        sys.exit('dune2.exe calls itself "%s", not %s' % (said, number))
    readme = folder / 'README.txt'
    text = readme.read_text().replace('Second Harvest for', 'Second Harvest v%s for' % number, 1)
    readme.write_text(text + 'LICENSES.txt names the software of others in it.\n', newline='\r\n')
    add_licences(folder)
    pack(folder, archive)


def pack(folder, archive):
    archive.unlink(missing_ok=True)
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for path in sorted(p for p in folder.rglob('*') if p.is_file()):
            out.write(path, Path(folder.name) / path.relative_to(folder))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (archive.parent / (archive.name + '.sha256')).write_text('%s  %s\n' % (digest, archive.name))
    print('%s\n  %.1f MB, sha256 %s' % (archive, archive.stat().st_size / 1e6, digest))


if __name__ == '__main__':
    main()
