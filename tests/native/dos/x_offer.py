"""Offer a text or a file to a window of X, as another program would.

  x_offer.py paste WINDOW TEXT    owns the clipboard and presses Ctrl+V
  x_offer.py drop WINDOW PATH     drops the file (XDND)

Only with ctypes and libX11, for the part window of launcher_check.py under
Xvfb. Ends with 0 once the window has fetched it, else with 1."""
import ctypes as C
import subprocess
import sys
import time
from pathlib import Path

x = C.CDLL('libX11.so.6')
Long, Text = C.c_ulong, C.c_char_p
SELECTION_REQUEST, SELECTION_NOTIFY, CLIENT_MESSAGE = 30, 31, 33
CURRENT = 0


class Message(C.Structure):
    _fields_ = [('type', C.c_int), ('serial', Long), ('sent', C.c_int), ('display', C.c_void_p), ('window', Long),
                ('kind', Long), ('format', C.c_int), ('data', C.c_long * 5)]


class Request(C.Structure):
    _fields_ = [('type', C.c_int), ('serial', Long), ('sent', C.c_int), ('display', C.c_void_p), ('owner', Long),
                ('requestor', Long), ('selection', Long), ('target', Long), ('property', Long), ('time', Long)]


class Notice(C.Structure):
    _fields_ = [('type', C.c_int), ('serial', Long), ('sent', C.c_int), ('display', C.c_void_p),
                ('requestor', Long), ('selection', Long), ('target', Long), ('property', Long), ('time', Long)]


class Event(C.Union):
    _fields_ = [('type', C.c_int), ('message', Message), ('request', Request), ('notice', Notice),
                ('room', C.c_long * 24)]


x.XOpenDisplay.restype = C.c_void_p
for name, result, *arguments in (
        ('XInternAtom', Long, C.c_void_p, Text, C.c_int), ('XDefaultRootWindow', Long, C.c_void_p),
        ('XCreateSimpleWindow', Long, C.c_void_p, Long, *[C.c_int] * 5, Long, Long),
        ('XSetSelectionOwner', C.c_int, C.c_void_p, Long, Long, Long), ('XPending', C.c_int, C.c_void_p),
        ('XNextEvent', C.c_int, C.c_void_p, C.c_void_p), ('XFlush', C.c_int, C.c_void_p),
        ('XSendEvent', C.c_int, C.c_void_p, Long, C.c_int, C.c_long, C.c_void_p),
        ('XChangeProperty', C.c_int, C.c_void_p, Long, Long, Long, C.c_int, C.c_int, Text, C.c_int)):
    function = getattr(x, name)
    function.restype, function.argtypes = result, arguments


def main():
    how, window, what = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    display = x.XOpenDisplay(None)
    if not display:
        return 1

    def atom(name):
        return x.XInternAtom(display, name.encode(), 0)

    own = x.XCreateSimpleWindow(display, x.XDefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0)
    selection = atom('CLIPBOARD' if how == 'paste' else 'XdndSelection')
    kind = atom('UTF8_STRING' if how == 'paste' else 'text/uri-list')
    data = what.encode() if how == 'paste' else (Path(what).absolute().as_uri() + '\r\n').encode()
    x.XSetSelectionOwner(display, selection, own, CURRENT)

    def tell(name, *values):
        event = Event()
        event.message = Message(CLIENT_MESSAGE, 0, 1, display, window, atom(name), 32,
                                (C.c_long * 5)(own, *values, *[0] * (4 - len(values))))
        x.XSendEvent(display, window, 0, 0, C.byref(event))

    if how == 'paste':
        x.XFlush(display)
        subprocess.Popen(['xdotool', 'key', 'ctrl+v'])
    else:
        tell('XdndEnter', 5 << 24, kind)
        tell('XdndPosition', 0, 100 << 16 | 100, CURRENT, atom('XdndActionCopy'))
        tell('XdndDrop', 0, CURRENT)
        x.XFlush(display)
    # A drop is over when the window says so. It would end with an X error if
    # this one were gone by then.
    fetched, end = False, time.time() + 120
    while time.time() < end and not (fetched and how == 'paste'):
        if not x.XPending(display):
            time.sleep(.02)
            continue
        event = Event()
        x.XNextEvent(display, C.byref(event))
        if event.type == CLIENT_MESSAGE and event.message.kind == atom('XdndFinished'):
            break
        if event.type != SELECTION_REQUEST:
            continue
        ask, answer = event.request, Event()
        known = ask.target == kind
        fetched |= known
        if known:
            x.XChangeProperty(display, ask.requestor, ask.property, ask.target, 8, 0, data, len(data))
        answer.notice = Notice(SELECTION_NOTIFY, 0, 1, display, ask.requestor, ask.selection, ask.target,
                               ask.property if known else 0, ask.time)
        x.XSendEvent(display, ask.requestor, 0, 0, C.byref(answer))
        x.XFlush(display)
    time.sleep(1)
    return 0 if fetched else 1


if __name__ == '__main__':
    sys.exit(main())
