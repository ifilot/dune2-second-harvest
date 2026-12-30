#!/usr/bin/env python3
"""The camera over the battle behind the menu moves evenly.

  python3 tests/native/dos/camera_check.py

Rehearses the menu of the launcher (app/rehearse.h) in hidden windows under
Xvfb, side by side: a rehearsal counts pictures, not time. The sizes are from
640 x 400 to 1920 x 1200. At each size it takes PICTURES successive pictures
of the window and measures between each two how far the camera has gone over
the ground, in dots of the window and parts of them: least squares over squares
of 32 dots where the menu leaves the battle free, and of those the median, so
that the units that drive about do not count. Then:
  even     each step is the mean step but for LIMIT dots, and the mean is what
           backdrop_camera of app/backdrop.c says, for that size
  steady   nothing in the ground flickers while it goes by: the first picture
           moved by the steps so far is each later one but for SHIMMER levels
           of 255, little more than the rounding of the colours
Rejections: with whole pixels of the map (dune2_whole) the steps are not even
at any size; and a ground of noise that is sampled in the plain way, linearly
between two pixels, does not pass as steady, but does by the spline of
screen.c (both worked out here, not drawn).
It needs numpy, Xvfb and the game; without one of them it ends with 77."""
import math
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
import backdrop_check as backdrop  # noqa: E402
import builds  # noqa: E402
import launcher_check as launcher  # noqa: E402
import xvfb  # noqa: E402
from adaptations_check import ROOT, check, failures  # noqa: E402

try:
    import numpy as np
except ImportError:
    np = None

backdrop.WORK = WORK = Path(os.environ.get('DUNE2_PORT_BUILD', ROOT / 'build/dune2/camera'))
PICTURES = 13
FIRST = 220             # ticks: here the camera goes across and down
SIZES = 2, 3, 4, 6      # of 320 x 200
LIMIT = .02             # dots
SHIMMER = .7            # the rounding alone is about .3
SQUARE = 32


def read(path):
    data = path.read_bytes()
    head = re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', data)
    width, height = int(head[1]), int(head[2])
    return np.frombuffer(data, np.uint8, width * height * 3, head.end()).reshape(height, width, 3).astype(float)


def rehearse(exe, scale, name, stall=2):
    """The pictures of the window, and where the battle is to be seen in them."""
    place = WORK / name
    shutil.rmtree(place, ignore_errors=True)
    place.mkdir(parents=True)
    # The stall gives the battle time to begin, however slow the drawing is.
    lines = ['wait 5', 'stall %d' % (1000 * stall), 'wait %d' % (FIRST - 5), 'picture menu.ppm']
    lines += ['window %02d.ppm' % i for i in range(PICTURES)]
    (place / 'menu.txt').write_text('\n'.join(lines) + '\n')
    environment = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    environment['LP_NUM_THREADS'] = '1' # OpenGL is drawn by the processor here
    done = subprocess.run([*xvfb.ON, '2000x1300', exe, '--rehearse', 'menu.txt',
                           '--game', launcher.GAME, '--saves', 'saves', '--window', '--mute', '--scale', str(scale)],
                          cwd=place, capture_output=True, text=True, errors='replace', timeout=900, env=environment)
    if done.returncode:
        sys.exit('FAIL: %s: exit %d\n%s' % (name, done.returncode, done.stderr[-1000:]))
    pictures = [read(place / ('%02d.ppm' % i)).sum(2) for i in range(PICTURES)]
    menu = read(place / 'menu.ppm')
    colors, count = np.unique(menu.reshape(-1, 3), axis=0, return_counts=True)
    free = (menu == colors[count.argmax()]).all(2) # the plain ground
    times = pictures[0].shape[0] // menu.shape[0]
    return pictures, np.kron(free, np.ones((times, times), bool))


def squares(free):
    """The corners of the squares with nothing of the menu in or beside them."""
    height, width = free.shape
    return [(y, x) for y in range(2, height - SQUARE - 2, SQUARE) for x in range(2, width - SQUARE - 2, SQUARE)
            if free[y - 2:y + SQUARE + 2, x - 2:x + SQUARE + 2].all()]


def smooth(picture):
    """So that the slope between two dots is that of the picture."""
    weights = np.convolve([1, 4, 6, 4, 1], [1, 4, 6, 4, 1]) / 256
    for _ in range(2): # down, then across
        wide = np.pad(picture, ((4, 4), (0, 0)), mode='edge')
        picture = sum(w * wide[i:i + len(picture)] for i, w in enumerate(weights)).T
    return picture


def cut(picture, places, size):
    """The squares of a picture, one behind the other."""
    y, x = np.array(places).T
    return np.lib.stride_tricks.sliding_window_view(picture, (size, size))[y, x]


def step(one, two, places):
    """How far the camera went to the right and down from one picture to the next."""
    down, across = np.gradient((one + two) / 2)
    a = np.stack([cut(p, places, SQUARE).reshape(len(places), -1) for p in (across, down)], 2)
    changed = cut(two - one, places, SQUARE).reshape(len(places), -1, 1)
    square = a.transpose(0, 2, 1) @ a
    edges = np.linalg.eigvalsh(square)[:, 0] > 5 * SQUARE ** 2 # both ways
    if not edges.any():
        return np.zeros(2), 0
    found = np.linalg.solve(square[edges], (a.transpose(0, 2, 1) @ changed)[edges])
    return np.median(found[:, :, 0], 0), len(found)


def shimmer(pictures, steps, places):
    """What is left between a later picture and the first one put where it
    belongs by then, in levels of 255: the most of all pictures."""
    edge = 16
    size = SQUARE + 2 * edge
    rise = (1 - np.cos(np.pi * (np.arange(12) + .5) / 12)) / 2 # no jump at the edge
    window = np.concatenate((rise, np.ones(size - 24), rise[::-1]))
    height, width = pictures[0].shape
    places = [(y - edge, x - edge) for y, x in places
              if min(y, x) >= edge and y + SQUARE + edge <= height and x + SQUARE + edge <= width]
    first = cut(pictures[0], places, size)
    first = np.fft.fft2((first - first.mean((1, 2), keepdims=True)) * np.outer(window, window))
    most = 0
    for picture, (across, down) in zip(pictures[1:], np.cumsum(steps, 0)):
        turn = np.exp(2j * np.pi * (np.fft.fftfreq(size)[:, None] * down + np.fft.fftfreq(size) * across))
        left = (cut(picture, places, size) - np.fft.ifft2(first * turn).real)[:, edge:-edge, edge:-edge]
        most = max(most, float(np.median(left.std((1, 2)))) / 3) # of the sum of three colours
    return most


def expected(scale):
    """The mean step of backdrop_camera, and a picture has the size of CAMERA_WIDTH."""
    text = (ROOT / 'src/native/app/backdrop.h').read_text()
    width, height = (int(re.search(r'CAMERA_%s = (\d+)' % w, text)[1]) for w in ('WIDTH', 'HEIGHT'))
    def at(tick):
        angle = tick / 60 * 2 * math.pi / 30
        return np.array([((1024 - width) / 2 - 2) * math.cos(angle), ((640 - height) / 2 - 2) * math.sin(angle)])
    return (at(FIRST + PICTURES - 1) - at(FIRST)) / (PICTURES - 1) * 320 * scale / width


def measure(exe, scale, name):
    pictures, free = rehearse(exe, scale, name)
    places = squares(free)
    if np.median([pictures[0][y, x:x + SQUARE].std() for y, x in places]) < 1: # the plain ground: a busy machine
        print('%s: no battle yet, once more with 40' % name)
        pictures, free = rehearse(exe, scale, name, 40)
    soft = [smooth(p) for p in pictures]
    steps, counts = zip(*(step(a, b, places) for a, b in zip(soft, soft[1:])))
    return np.array(steps), min(counts), shimmer(pictures, steps, places)


def sampled(spline):
    """The shimmer of a ground of noise in a window of 1280, by the spline of screen.c or linearly."""
    ground = np.random.default_rng(1).normal(380, 60, (256, 256))
    pictures = []
    for i in range(PICTURES):
        at = np.arange(256) * .725 + 6 + i * .1
        whole, f = at.astype(int), at % 1
        g = 1 - f
        weights = {0: g, 1: f} if not spline else {
            -1: g ** 3 / 6, 0: (4 - 6 * f ** 2 + 3 * f ** 3) / 6, 1: (4 - 6 * g ** 2 + 3 * g ** 3) / 6, 2: f ** 3 / 6}
        rows = sum(ground[whole + k] * w[:, None] for k, w in weights.items())
        pictures.append(sum(rows[:, whole + k] * w for k, w in weights.items()))
    return shimmer(pictures, np.full((PICTURES - 1, 2), .1 / .725), squares(np.ones((256, 256), bool)))


def main():
    if np is None or not xvfb.there() or not (launcher.GAME / 'DUNE.PAK').is_file():
        print('NOT RUN: it needs numpy, Xvfb and the game in %s' % launcher.GAME)
        return 77
    good, whole = backdrop.programs('dune2', 'dune2_whole')

    def even(scale):
        steps, count, moving = measure(good, scale, 'even-%d' % scale)
        wanted, mean = expected(scale), steps.mean(0)
        off = np.abs(steps - mean).max()
        size = '%d x %d' % (320 * scale, 200 * scale)
        check(count >= 10 and off < LIMIT, '%s: steps %s from %d squares' % (size, steps.round(3).tolist(), count))
        check(np.abs(mean - wanted).max() < LIMIT, '%s: the mean step is %s and not %s' % (size, mean, wanted))
        check(moving < SHIMMER, '%s: it shimmers by %.2f levels' % (size, moving))
        print('%s: %d steps of %.3f across and %.3f down (%.3f, %.3f by the curve), none further than %.4f from it; '
              'shimmer %.2f levels of 255; %d squares' % (size, len(steps), *mean, *wanted, off, moving, count))

    def jumping(scale):
        steps, _, _ = measure(whole, scale, 'whole-%d' % scale)
        off = np.abs(steps - steps.mean(0)).max()
        check(off > 5 * LIMIT, 'rejection: whole pixels pass at %d: %.4f' % (scale, off))
        print('rejection: whole pixels, %d x %d: across %s' % (320 * scale, 200 * scale,
                                                               ' '.join('%.2f' % s for s in steps[:, 0])))
    # The largest first: it takes longest.
    builds.together(*[lambda scale=scale: even(scale) for scale in reversed(SIZES)],
                    *[lambda scale=scale: jumping(scale) for scale in SIZES[:3]])
    plain, ours = sampled(False), sampled(True)
    check(plain > 2 * SHIMMER > 2 * ours, 'rejection: noise shimmers by %.2f linearly, %.2f by the spline' % (plain, ours))
    print('rejection: noise sampled linearly shimmers by %.2f levels, by the spline %.2f' % (plain, ours))
    print('%d failures' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
