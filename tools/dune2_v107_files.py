"""Make the game folder of Dune II v1.07 with Westwood's official patch.

  python3 tools/dune2_v107_files.py [--out-dir build/dune2/v107-files]
      Unpacks the two tracked ZIPs of binaries/ (the game v1.0 and the
      patch), puts Westwood's byte back in the copy of DUNE2.EXE, runs
      PATCH.EXE in DOSBox on the copy and checks the SHA-256 of every
      file before and after. The v1.07 folder is OUT-DIR/game. A folder
      that is there already is checked and not made again.
  python3 tools/dune2_v107_files.py --check [--out-dir DIR]
      Only check the folder. Exit 1 when a file is missing or differs.
  python3 tools/dune2_v107_files.py --self-test [--out-dir DIR]
      Rejection tests on the finished folder: one byte altered in a copy
      of each patched file, a missing file and an unaltered v1.0 folder
      must all be refused, and PATCH.EXE must refuse the DUNE2.EXE of our
      ZIP as it is (the byte 4DF5Bh not put back).

The files are original game files: the output folder must lie outside the
part of the tree that Git tracks (build/ is ignored). binaries/ is only
read. The byte: tools/dune2_reference.py.
"""
import argparse
import hashlib
import io
import os
import shutil
import subprocess
import tempfile
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME_ZIP = 'Dune-II-The-Building-of-a-Dynasty_DOS_EN.zip'
PATCH_ZIP = 'Dune-II-The-Building-of-a-Dynasty_Patch_DOS_EN_Official-107-Patch.zip'
OUT = ROOT / 'build/dune2/v107-files'
BYTE = (0x4df5b, 0xeb, 0x74)            # file offset, value in our ZIP, value Westwood's compiler wrote
WESTWOOD = '1719d55103a6171626b58fa6c7d10cf821bdcf714e04ad9ae628bc8d8167ef38'
PATCH_FILES = {
    'PATCH.EXE': 'a80d0e2c8b6a8655e52030278966501a303cc1dfbe2caf4b8500d710062670f6',
    'PATCH.RTP': '3e4d9317d7d3e3e5fa92fc0866e2a578f78e748f7435870bb69728d63006e1db'}
# v1.0, as in the ZIP.
OLD = {
    'ATRE.PAK': 'c1aafc875fb03de63372de2c8dae2c807cc494f3ec11db166e69dc937a342c80',
    'DUNE.CFG': '433bc7eb88158f3305c4da10d3c4a8e13361f1caf58bc704b4f7ea05b5fc0e90',
    'DUNE.PAK': 'aa70446f4bc4f82675bc94a5f2706140c641d9e14afbcf7ad2a16b63746dc5c4',
    'DUNE2.EXE': 'd49f45729babd298fd72d0f623cc3cfaa4c3d144ab38e53f24355f2208b4e5a0',
    'DUNE2.ICO': '021ce23ec4f2dd6a9993416c38c3e92c51ff6442b82d12fea3f1582cad6b1f3e',
    'DUNE2.PIF': 'b1687445e88edf769da811ee7d0c747f8cd662b9c76d9adcedc71b520f42258b',
    'ENGLISH.PAK': '2a95e96c8302afdead2884b5822014f266ce2aac495f821bb08eaccf2f5fc0df',
    'FINALE.PAK': 'c055be8d06df1a3477cf22f1459d11a9ce1c7d597ad079f65e19f9a76add8186',
    'HARK.PAK': '3334ce3f083c850860189c399a19005c67a0924afa9629f5714f3bd15ca6f993',
    'INTRO.PAK': '3a4643f583ebc33dacbd2092d53beacb5ec71525115d702c86463c691763d768',
    'INTROVOC.PAK': '272c8060265cf0ddfdf44fcead999caa393864b05a8476f7c1f75e270abc148c',
    'MENTAT.PAK': '750356ff40f92d07ceceb0b355b0405791d02c0889c0bef33727cb519b0f200b',
    'MERC.PAK': '772642c12a97d536689bc77e07c9fd1dca7c0ee33877ab59fdee9cabedd3ea0a',
    'ONETIME.DAT': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
    'OPTIONS.CFG': '3ace012f9d1919a645a7b07487fcfd85d88d9f64bd3396890776cd20e0c98f68',
    'ORDOS.PAK': 'f8f947648409ad8065796394c2a90b7e242862a372aadd7c30dbc7ec88306814',
    'SCENARIO.PAK': '937027b2e6195465dda36d0b3da6fd3e06e60ec178bfd4c68b3aa066cd8ffa5f',
    'SETUP.EXE': '42271c36377059e838f4c92fc3a5afc4736599f832650352aa321c776995e5f6',
    'SETUPENG.DIP': 'a798b6e438adc6152b7bfcb01c00915c58c4c3df88ab6aca04c50f4efdc2eff7',
    'SOUND.PAK': '7f86259630dbdfc07f81dba4986723dc9a00545b1ddbf5b2c14242ebf6f692be',
    'VOC.PAK': '7d1abc99efba007017e163a306a1e11df9a41a4cc45e1c6dfa099d81636575ea'}
# What the patch changes.
PATCHED = {
    'DUNE.PAK': 'a310947048e6ecd115ab323efd15916da6463904d1b1c067d9942eb597e82697',
    'DUNE2.EXE': '219e2b2f18f8563cf44a47f7bbcd8a3d4c671cd901d54e500c68ab44d0169546',
    'ENGLISH.PAK': 'a22e19b861b3aafd855a782d63736842a4768a2406fd14d014e485ff2e52fb22',
    'FINALE.PAK': 'a2c7a08a88ce5160420edb5efaa02fcea0e67acaed1f9f50230306e16495e879',
    'INTRO.PAK': '6289dea784e2f49f0c50008f52424f87667ec7f160245b69dd4be7be75682c81',
    'MENTAT.PAK': '3553b6210aab1502bf9a189a9d8fdae2c076ce9c39bc5998c3843316871b635e',
    'SCENARIO.PAK': '948469aa556da82f59b48c0d032787c973d7062acf6ed028ba4b789b9b237821',
    'SETUP.EXE': '117dc92b837a62b795017d8ae2f11d19ef641792b9f9f8aa1ea752e2e0bd6e8d',
    'SETUPENG.DIP': 'aa0a6687cdc61d0381723a2247fee5d4aa6d9a6d4925928c477a505f0c9d8d0e'}
NEW = dict(OLD, **PATCHED)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def need(ok, message):
    if not ok:
        raise SystemExit('FAIL: ' + message)


def problems(folder, wanted):
    """Files of the folder that are missing, different or not expected."""
    if not folder.is_dir():
        return ['no folder ' + str(folder)]
    found = {p.name: p for p in folder.iterdir()}
    out = ['missing ' + n for n in sorted(set(wanted) - set(found))]
    out += ['not expected: ' + n for n in sorted(set(found) - set(wanted))]
    out += ['%s has another sha256' % n for n in sorted(set(wanted) & set(found)) if sha(found[n].read_bytes()) != wanted[n]]
    return out


def unpack(archive, wanted, folder):
    """The wanted files of a ZIP by their plain names, with their file times. Names are never used as paths."""
    for item in archive.infolist():
        name = item.filename.rsplit('/', 1)[-1].upper()
        if name not in wanted:
            continue
        data = archive.read(item)
        need(sha(data) == wanted[name], '%s in the ZIP has another sha256' % name)
        (folder / name).write_bytes(data)
        stamp = time.mktime(item.date_time + (0, 0, -1))
        os.utime(folder / name, (stamp, stamp))
    need(not problems(folder, wanted), 'the ZIP does not hold every file: %s' % ', '.join(problems(folder, wanted)))


def run_patch(args, work, westwood):
    """A fresh v1.0 folder with the patch applied to it. Returns the folder and the text PATCH.EXE wrote."""
    game, patch = work / 'game', work / 'patch'
    game.mkdir()
    patch.mkdir()
    with zipfile.ZipFile(args.binaries / GAME_ZIP) as archive:
        unpack(archive, OLD, game)
    with zipfile.ZipFile(args.binaries / PATCH_ZIP) as archive:
        with zipfile.ZipFile(io.BytesIO(archive.read('dunefix.exe'))) as inner:
            unpack(inner, PATCH_FILES, patch)
    if westwood:
        exe = bytearray((game / 'DUNE2.EXE').read_bytes())
        at, ours, theirs = BYTE
        need(exe[at] == ours, 'the byte at %05Xh is not %02Xh' % (at, ours))
        exe[at] = theirs
        need(sha(exe) == WESTWOOD, "Westwood's DUNE2.EXE")
        when = (game / 'DUNE2.EXE').stat().st_mtime
        (game / 'DUNE2.EXE').write_bytes(exe)
        os.utime(game / 'DUNE2.EXE', (when, when))
    for name in PATCH_FILES:
        shutil.copy2(patch / name, game / name)
    (work / 'dosbox.conf').write_text('[dosbox]\nmemsize=16\n[cpu]\ncore=normal\ncycles=max\n[mixer]\nnosound=true\n')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', LD_LIBRARY_PATH=args.library_path)
    done = subprocess.run([args.dosbox, '-conf', str(work / 'dosbox.conf'), '-c', 'mount c "%s"' % game, '-c', 'C:',
                           '-c', 'PATCH -VERBOSE -NOBACKUP > OUT.TXT', '-c', 'exit'], env=env, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
    (work / 'dosbox.log').write_bytes(done.stdout)
    log = game / 'OUT.TXT'
    text = log.read_bytes().decode('cp437') if log.is_file() else ''
    (work / 'patch.txt').write_text(text)
    for name in list(PATCH_FILES) + ['OUT.TXT']:
        (game / name).unlink(missing_ok=True)
    return game, text


def make(args):
    out = args.out_dir.resolve()
    if (out / 'game').exists():
        wrong = problems(out / 'game', NEW)
        need(not wrong, '%s is not the v1.07 folder (%s); remove it or give another --out-dir' % (out / 'game', ', '.join(wrong)))
        print('PASS: %s holds v1.07 already, %d files checked' % (out / 'game', len(NEW)))
        return
    out.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(dir=out, prefix='run-'))
    game, text = run_patch(args, work, True)
    need(text.count('Verifying - Passed!') == len(PATCHED), 'PATCH.EXE did not pass %d files, see %s' % (len(PATCHED), work / 'patch.txt'))
    wrong = problems(game, NEW)
    need(not wrong, 'after the patch: %s (%s)' % (', '.join(wrong), work))
    (work / 'patch.txt').replace(out / 'patch.txt')
    try:
        game.replace(out / 'game')
    except OSError:  # another run at the same time was first
        need(not problems(out / 'game', NEW), '%s is not the v1.07 folder' % (out / 'game'))
    shutil.rmtree(work)
    print('PASS: made %s with PATCH.EXE, %d of %d files patched, all sha256 checked' % (out / 'game', len(PATCHED), len(NEW)))


def self_test(args):
    source = args.out_dir.resolve() / 'game'
    need(not problems(source, NEW), 'make the folder first')
    with tempfile.TemporaryDirectory(dir=args.out_dir.resolve(), prefix='test-') as name:
        work = Path(name)
        copy = work / 'copy'
        shutil.copytree(source, copy)
        cases = 0
        for file in PATCHED:
            data = bytearray((copy / file).read_bytes())
            data[len(data) // 2] ^= 1
            (copy / file).write_bytes(data)
            need(problems(copy, NEW) == ['%s has another sha256' % file], 'an altered %s was accepted' % file)
            shutil.copy2(source / file, copy / file)
            cases += 1
        (copy / 'VOC.PAK').unlink()
        need(problems(copy, NEW) == ['missing VOC.PAK'], 'a missing file was accepted')
        need(len(problems(source, OLD)) == len(PATCHED), 'the v1.0 table accepted v1.07 files')
        (work / 'raw').mkdir()
        game, text = run_patch(args, work / 'raw', False)
        need('Invalid' in text and len(problems(game, NEW)) > 0, 'PATCH.EXE accepted the DUNE2.EXE of the ZIP: %s' % text[-300:])
        cases += 3
    print('PASS self-test: %d wrong folders refused, PATCH.EXE refuses DUNE2.EXE without the byte' % cases)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out-dir', type=Path, default=OUT)
    parser.add_argument('--binaries', type=Path, default=ROOT / 'binaries')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--self-test', action='store_true')
    parser.add_argument('--dosbox', default=os.environ.get('DOSBOX', '/usr/bin/dosbox'))
    parser.add_argument('--library-path', default=os.environ.get('DOSBOX_LIBRARY_PATH', '/usr/lib/x86_64-linux-gnu'))
    args = parser.parse_args()
    if args.self_test:
        self_test(args)
    elif args.check:
        wrong = problems(args.out_dir / 'game', NEW)
        need(not wrong, ', '.join(wrong))
        print('PASS: %d files of v1.07' % len(NEW))
    else:
        make(args)


if __name__ == '__main__':
    main()
