"""Try the host around the machine with the stand-in program host_demo.c.

  python3 tests/native/dos/host_check.py [--no-window] [--write-answers]

Builds src/native/dos/CMakeLists.txt with AddressSanitizer in
build/dos-check, then:
  script   host_demo.txt played twice gives the same answers, with checksums
           of the frames, and those of host_demo.answers; each change of the
           script, the arguments or the clock gives others; mistakes are
           refused
  session  host_demo.json recorded and checked with host_session.py; the
           scripts it leaves give the same answers when played alone; a
           click that is not sent makes it fail
  window   under Xvfb with the real clock: every key and the mouse, sent with
           xdotool, arrive as the script sends them; the picture is read
           back in three sizes, the whole screen and as 4:3
  clock    host_clock_check.py: --clock against the original's time()
Needs cmake, ninja; for the window xvfb-run and xdotool."""
import argparse
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
BUILD = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT/'build/dos-check'))
SCRIPT, ANSWERS = HERE/'host_demo.txt', HERE/'host_demo.answers'
CLOCK, NUMBER = '1992-12-01 12:00:00', '3'
# Text of the script to replace, and what the program must then notice.
CHANGES = [('key a+b', 'key a+n'), ('tick 30', 'tick 31'), ('click 80 150', 'click 81 150'),
           ('press right', 'press left'), ('at 1.75', 'at 1.79'), ('C8 FF', 'C8 FE'), ('ticks 30', 'ticks 32')]
MISTAKES = ['jump', 'key Nokey', 'wait', 'wait 1x', 'at -1', 'mouse 320 0', 'mouse 1 2 3 4', 'press up', 'scan 100',
            'type', 'tick 1 2', 'window']
KEYS = '''Escape BackSpace Tab Return Control_L Shift_L Shift_R KP_Multiply Alt_L space F1 F2 F3 F4 F5 F6 F7 F8 F9 F10
KP_Home KP_Up KP_Prior KP_Subtract KP_Left KP_Begin KP_Right KP_Add KP_End KP_Down KP_Next KP_Insert KP_Delete F12 KP_Enter
Control_R KP_Divide Alt_R Home Up Prior Left Right End Down Next Insert Delete minus equal bracketleft bracketright
semicolon apostrophe grave backslash comma period slash plus exclam question shift+Tab ctrl+alt+x Caps_Lock Num_Lock
Num_Lock Caps_Lock Scroll_Lock'''.split() + list('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789')
# By name xdotool presses the left key of the kind with these.
CODES = {'Shift_R': '62', 'Control_R': '105', 'Alt_R': '108'}
bad = []


def report(good, what, detail=''):
    print('%s  %s%s' % ('ok    ' if good else 'FAILED', what, '  '+detail if detail and not good else ''), flush=True)
    if not good:
        bad.append(what)


def play(text, work, *options, arguments=(NUMBER,), clock=CLOCK):
    done = subprocess.run([BUILD/'host_demo', '--headless', '--virtual-clock', '--clock', clock, '--script', '-',
                           '--saves', work/'saves', *options, '--', *arguments],
                          input=text, capture_output=True, text=True, timeout=60)
    return done.returncode, done.stdout, done.stderr


def check_script(work, write):
    text = SCRIPT.read_text()
    first, second = play(text, work), play(text, work)
    report(first[0] == 0 and first[1].count('frame') == 5, 'the script is done to its end', str(first))
    report(first == second, 'the second time everything is the same')
    report((work/'saves/DEMO.SAV').stat().st_size == 32, 'the program has written its file')
    if write:
        ANSWERS.write_text(first[1])
    report(first[1] == ANSWERS.read_text(), 'the checksums are those of '+ANSWERS.name)
    for old, new in CHANGES:
        play_changed = play(text.replace(old, new), work)
        report(text.count(old) == 1 and play_changed[0] == 0 and play_changed[1] != first[1], 'noticed: '+new)
    report(play(text, work, arguments=('4',))[1] != first[1], 'noticed: another argument')
    report(play(text, work, clock='1992-12-01 12:00:01')[1] != first[1], 'noticed: another clock')
    for line in MISTAKES:
        report(play(line+'\n', work)[0] == 2, 'refused: '+line)
    for line, wanted in [('key x\nexit 1 3', 0), ('key a\nexit 1 4', 0), ('key x\nexit 1', 3), ('exit 1', 3),
                         ('key Escape\nwait 1\nframe', 3), ('wait .1\nquit\njump', 0)]:
        status = play(line+'\n', work)[0]
        report(status == wanted, 'status %d after: %s' % (wanted, line.replace('\n', '; ')), str(status))


def session_keys():
    """The names of all keys in the session files for the original."""
    def walk(actions):
        for action in actions:
            if action[0] == 'key':
                yield action[1]
            elif action[0] == 'repeat':
                yield from walk(action[2])
    names = set()
    for path in sorted((ROOT/'tests/dune2/play_session').glob('*.json')):
        points = json.loads(path.read_text())
        for point in points.get('checkpoints', []):
            names.update(walk(point.get('actions', [])))
    return sorted(names)


def check_session(work):
    names = session_keys()
    done = play(''.join('key %s\n' % name for name in names), work, arguments=(NUMBER, 'keys do nothing'))
    report(len(names) >= 40 and done[0] == 0, 'the %d keys of the sessions for DOS are known' % len(names), done[2])
    def session(name, *options):
        return subprocess.run([sys.executable, HERE/'host_session.py', '--program', BUILD/'host_demo', '--session',
                               HERE/'host_demo.json', '--assets', HERE, '--out-dir', work/name, *options, '--', NUMBER],
                              capture_output=True, text=True, timeout=300)
    done = session('reference', '--record')
    report(done.returncode == 0, 'a session is recorded', done.stdout+done.stderr)
    done = session('check', '--reference', work/'reference')
    report(done.returncode == 0, 'and passes', done.stdout+done.stderr)
    for run in '12':
        again = play((work/'check'/('run%s.script' % run)).read_text(), work)
        report(again[:2] == (0, (work/'check'/('run%s.answers' % run)).read_text()),
               'the script of its run %s gives the same frames alone' % run, again[2])
    done = session('ignored', '--reference', work/'reference', '--ignore-click', '1', '--no-again')
    report(done.returncode == 1 and 'mismatch in clicks' in done.stdout, 'a click not sent makes it fail', done.stdout)


def recorded(path):
    """The events of a file of --record, without the times."""
    return [line for line in path.read_text().splitlines() if not line.startswith('at ')]


def close_window(window):
    """What a window manager sends for the close button."""
    x11 = ctypes.CDLL('libX11.so.6')
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XInternAtom.restype = ctypes.c_ulong
    x11.XInternAtom.argtypes = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int
    x11.XSendEvent.argtypes = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.c_void_p
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    display = x11.XOpenDisplay(None)
    event = (ctypes.c_long*24)()          # XClientMessageEvent, all in words
    event[0] = 33                         # ClientMessage
    event[4] = int(window)
    event[5] = x11.XInternAtom(display, b'WM_PROTOCOLS', 0)
    event[6] = 32
    event[7] = x11.XInternAtom(display, b'WM_DELETE_WINDOW', 0)
    x11.XSendEvent(display, int(window), 0, 0, event)
    x11.XCloseDisplay(display)            # sends what is waiting


class Port:
    """The demo in a window, driven through a pipe and with xdotool."""

    def __init__(self, work, *options):
        self.path = work/'window.record'
        self.port = subprocess.Popen([BUILD/'host_demo', '--script', '-', '--mute', '--saves', work/'saves', '--record',
                                      self.path, *options, '--', NUMBER, 'keys do nothing'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.settle()
        self.window = self.xdo('search', '--sync', '--name', '^Dune II$').split()[-1]
        self.xdo('windowfocus', '--sync', self.window)

    def xdo(self, *words):
        return subprocess.run(['xdotool', *map(str, words)], check=True, capture_output=True, text=True, timeout=30).stdout

    def ask(self, line, kind):
        self.port.stdin.write(line+'\n')
        self.port.stdin.flush()
        for answer in self.port.stdout:
            if answer.startswith(kind+' '):
                return answer.split(' ', 1)[1].strip()
        sys.exit('the window is gone')

    def settle(self):
        self.ask('wait 0.1\necho', 'echo')

    def move(self, x, y):
        self.xdo('mousemove', '--window', self.window, x, y)
        self.settle()

    def end(self):
        self.port.stdin.write('press middle\nexit 1\n')
        self.port.stdin.close()
        status = self.port.wait(30)
        return status, recorded(self.path)


def check_window(work):
    script = work/'keys.record'
    play(''.join('key %s\n' % k for k in KEYS), work, '--record', script, arguments=(NUMBER, 'keys do nothing'))
    port = Port(work, '--scale', '3')
    report(port.ask('window', 'window') == '960x600 equal', 'picture of 960x600 read back')
    for key in KEYS:
        port.xdo('key', '--delay', '1', CODES.get(key, key))
        port.settle()
    wanted_keys = recorded(script)
    port.move(700, 500)
    for x, y in ((1, 1), (3, 2), (959, 599), (480, 300)):
        port.move(x, y)
    port.xdo('mousedown', 1)
    port.move(483, 303)
    port.xdo('mouseup', 1)
    port.xdo('click', 3)
    port.settle()
    port.xdo('windowsize', '--sync', port.window, 1000, 700)
    port.settle()
    report(port.ask('window', 'window') == '1000x700 equal', 'picture of 1000x700 read back')
    port.move(5, 5)       # beside the picture, which begins at 20, 50
    port.move(500, 350)
    port.xdo('key', 'F11')
    port.settle()
    time.sleep(.5)
    full = port.ask('window', 'window')
    report(full == '1300x900 equal', 'picture of the whole screen read back', full)
    port.xdo('key', 'F11')
    port.settle()
    time.sleep(.5)
    back = port.ask('window', 'window')
    report(back == '1000x700 equal', 'and back', back)
    port.xdo('windowfocus', '--sync', port.window)
    port.settle()
    port.xdo('keydown', 'b')
    time.sleep(1)
    port.xdo('keyup', 'b')
    port.settle()
    status, events = port.end()
    report(status == 0, 'the program ends in the window', str(status))
    keys = [e for e in events if e.startswith('scan')]
    count = len(wanted_keys)
    wrong = next((i for i in range(count) if i >= len(keys) or keys[i] != wanted_keys[i]), None)
    report(wrong is None, '%d keys, %d codes, as the script has them' % (len(KEYS), count),
           'code %s: %s' % (wrong, keys[wrong-4:wrong+5] if wrong is not None else ''))
    repeats = keys[count:]
    report(repeats[:3] == ['scan 30']*3 and repeats.count('scan B0') == 1 and repeats[-1] == 'scan B0',
           'a key held repeats its code', str(repeats))
    moves = [e for e in events if e.startswith('mouse')]
    wanted = ['mouse 0 0 0', 'mouse 1 0 0', 'mouse 319 199 0', 'mouse 160 100 0', 'mouse 160 100 1', 'mouse 161 101 1',
              'mouse 161 101 0', 'mouse 161 101 2', 'mouse 161 101 0']
    at = moves.index(wanted[0]) if wanted[0] in moves else 0
    report(moves[at:at+len(wanted)] == wanted, 'mouse moves and buttons', str(moves))
    report('mouse 0 0 0' in moves[at+len(wanted):] and 'mouse 160 100 0' in moves[at+len(wanted):],
           'mouse beside the picture and in a larger window', str(moves[at+len(wanted):]))

    port = Port(work, '--scale', '2', '--tall')
    report(port.ask('window', 'window') == '640x480 equal', '4:3 picture of 640x480 read back')
    port.move(0, 0)
    port.move(320, 240)
    port.move(639, 479)
    port.move(100, 239)
    status, events = port.end()
    report(status == 0 and [e for e in events if e[-1] == '0'] [-3:] == ['mouse 160 100 0', 'mouse 319 199 0', 'mouse 50 99 0'],
           'mouse in the 4:3 picture', str(events))
    port = Port(work, '--scale', '1')
    port.port.stdin.close()       # the end of the script: the user goes on
    time.sleep(.5)
    report(port.port.poll() is None, 'after the script the program goes on')
    close_window(port.window)
    report(port.port.wait(10) == 0, 'the close button ends it with status 0')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-window', action='store_true')
    parser.add_argument('--write-answers', action='store_true')
    parser.add_argument('--inside', action='store_true', help=argparse.SUPPRESS)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='host_check_') as work:
        work = Path(work)
        if args.inside:
            check_window(work)
            return bool(bad)
        windowed = False
        for command in (['cmake', '-S', ROOT/'src/native/dos', '-B', BUILD, '-G', 'Ninja', '-DSANITIZE=ON'],
                        ['cmake', '--build', BUILD]):
            done = subprocess.run(command, capture_output=True, text=True)
            warnings = re.findall(r'.*(?:warning|error):.*', done.stdout+done.stderr)
            if done.returncode:
                sys.exit(done.stdout+done.stderr)
            windowed |= 'Host with a window' in done.stdout
        report(not warnings, 'built without a warning', '\n'.join(warnings))
        check_script(work, args.write_answers)
        check_session(work)
        done = subprocess.run([sys.executable, HERE/'host_clock_check.py', BUILD/'host_demo'], capture_output=True, text=True)
        if 'unicorn' in done.stderr:
            print('NOT RUN: the comparison of --clock with the original (no unicorn; see PYTHONPATH)')
        else:
            report(done.returncode == 0, '--clock gives what time() of the original gives', done.stdout+done.stderr)
        if args.no_window:
            print('NOT RUN: the window (--no-window)')
        elif not (shutil.which('xvfb-run') and shutil.which('xdotool')) or \
                not windowed:
            print('NOT RUN: the window (xvfb-run, xdotool or its libraries are missing)')
        else:
            # LeakSanitizer reports what the OpenGL driver keeps.
            environment = dict(os.environ, ASAN_OPTIONS='detect_leaks=0', LIBGL_ALWAYS_SOFTWARE='1')
            environment.pop('WAYLAND_DISPLAY', None)
            done = subprocess.run(['xvfb-run', '-a', '-s', '-screen 0 1300x900x24', sys.executable, __file__, '--inside'],
                                  env=environment)
            if done.returncode:
                bad.append('window')
    print('host_check: '+('FAILED: '+', '.join(bad) if bad else 'all passed'))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
