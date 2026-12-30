#!/usr/bin/env python3
"""A program on an X server of its own that nobody sees.

  python3 tests/native/dos/xvfb.py [WIDTHxHEIGHT] PROGRAM [ARGUMENT ...]

As xvfb-run -a, but that one looks for a free number first and starts the
server with it afterwards: of two that begin together one finds no server, or
loses it when the other ends. Here a number is drawn and Xvfb, which locks it,
says when it is ready, or ends when the number is taken, and another is drawn.
(Xvfb -displayfd without a number would look for one itself, but for ever where
/tmp/.X11-unix cannot be written, as under WSL.)
From a check: [*xvfb.ON, PROGRAM, ...], where xvfb.there() says whether it can."""
import os
import random
import re
import shutil
import subprocess
import sys

ON = [sys.executable, os.path.abspath(__file__)]


def there():
    return shutil.which('Xvfb') is not None


def start(number, size):
    """The server when it is ready, or None."""
    reads, writes = os.pipe()
    server = subprocess.Popen(['Xvfb', ':%d' % number, '-displayfd', str(writes), '-screen', '0', size + 'x24', '-nolisten', 'tcp'],
                              pass_fds=[writes], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(writes)
    with os.fdopen(reads) as said:
        if said.readline().strip() == str(number):
            return server
    server.terminate()
    server.wait()
    return None


def main():
    words, size = sys.argv[1:], '1280x1024'
    if words and re.fullmatch(r'\d+x\d+', words[0]):
        size = words.pop(0)
    if not words:
        sys.exit(__doc__)
    for _ in range(50):
        number = random.randrange(200, 30000)
        server = start(number, size)
        if server:
            break
    else:
        sys.exit('Xvfb does not start')
    try:
        environment = {k: v for k, v in os.environ.items() if k not in ('XAUTHORITY', 'WAYLAND_DISPLAY')}
        status = subprocess.run(words, env=dict(environment, DISPLAY=':%d' % number)).returncode
    finally:
        server.terminate()
        server.wait()
    return 128 - status if status < 0 else status


if __name__ == '__main__':
    sys.exit(main())
