"""The option --clock of the host against time() of the original.

  python3 tests/native/dos/host_clock_check.py PROGRAM

PROGRAM is the build of host_demo.c. The original routines tzset, which the
startup of Borland calls, and time run under the emulator with a DOS clock of
this test and without the variable TZ. Reads, with the demo, what the port
gives for the same clock: the 32 squares in row 104 of its picture. Only
winter dates: from April to October the original takes off an hour, which
the option does not."""
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]/'tools'))
from dune2_port_emu import Machine

DATES = ['1992-12-01 12:00:00', '1992-02-29 23:59:58', '1993-01-01 00:00:00', '1996-03-01 07:08:09',
         '2000-12-31 20:30:40']


def original(when):
    m = Machine()

    def dos(machine):
        service = machine.reg('ah')
        if service == 0x2a:
            machine.set_reg('cx', when.year)
            machine.set_reg('dx', when.month << 8 | when.day)
        elif service == 0x2c:
            machine.set_reg('cx', when.hour << 8 | when.minute)
            machine.set_reg('dx', when.second << 8)
        else:
            raise RuntimeError('INT 21h, AH=%02X' % service)

    m.on_int = {0x21: dos}
    # An environment without variables: a table with a null pointer.
    segment, offset = m.symbol('_environ')
    m.write(segment, offset, b''.join(v.to_bytes(2, 'little') for v in m.far(m.alloc(1))))
    m.call('_tzset')
    ax, dx = m.call('_time', 0, 0)
    return dx << 16 | ax


def port(program, text):
    with tempfile.TemporaryDirectory() as work:
        picture = Path(work)/'picture'
        subprocess.run([program, '--headless', '--virtual-clock', '--clock', text, '--saves', work+'/s', '--script', '-'],
                       input='wait 0.3\nframe %s\n' % picture, text=True, check=True, capture_output=True)
        data = picture.read_bytes()[-192000:]
    return sum(1 << i for i in range(32) if data[3*(106*320+10+9*i)] == 255)


bad = 0
for text in DATES:
    theirs, ours = original(datetime.strptime(text, '%Y-%m-%d %H:%M:%S')), port(sys.argv[1], text)
    print('%s  original %d  port %d  %s' % (text, theirs, ours, 'equal' if theirs == ours else 'DIFFERENT %+d' % (ours-theirs)))
    bad += theirs != ours
# The comparison has to see a second.
if original(datetime(1992, 12, 1, 12, 0, 1)) == port(sys.argv[1], DATES[0]):
    print('NOT REJECTED: another second')
    bad += 1
sys.exit(bool(bad))
