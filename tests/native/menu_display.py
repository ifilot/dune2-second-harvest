"""The launcher in a hidden window without the files of the game.

  menu_display.py DUNE2

It asks for the folder, refuses a wrong one, and shows the menu behind that
page, from where Classic asks again. F11 changes the screen, but not that of a
check. Without the game there is no battle: the window shows the plain ground.
A picture depends on its script alone, not on the time that a step takes: the
same script with stops between its lines gives the same ones, the blinking
cursor among them. Nothing is remembered, and no engine starts."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as work:
    work = Path(work)
    program = work / exe.name
    shutil.copy2(exe, program)
    for library in exe.parent.glob('*.dll'):
        shutil.copy2(library, work)
    (work / 'menu.txt').write_text(
        'wait 20\npicture asks.ppm\ntype nowhere\nkey Enter\nwait 2\npicture refuses.ppm\n'
        'key Escape\nwait 40\npicture menu.ppm\nwindow whole.ppm\nkey Enter\nwait 20\nkey Escape\nwait 40\n'
        'picture again.ppm\nkey F11\nwait 2\nwindow again-whole.ppm\n')
    done = subprocess.run([program, '--rehearse', 'menu.txt', '--saves', 'saves', '--scale', '2'], cwd=work, check=True,
                          capture_output=True, text=True)
    assert done.stdout.split('\n')[0].strip() == 'full screen: on'
    whole = (work / 'whole.ppm').read_bytes()
    assert whole.startswith(b'P6\n640 400\n') and whole == (work / 'again-whole.ppm').read_bytes()
    pictures = {name: (work / (name + '.ppm')).read_bytes() for name in ('asks', 'refuses', 'menu', 'again')}
    assert len(set(pictures.values())) == 3 and pictures['menu'] == pictures['again']
    assert not (work / 'second-harvest.cfg').exists() and not (work / 'saves').exists()
    (work / 'menu.txt').write_text('key Nothing\n')
    assert subprocess.run([program, '--rehearse', 'menu.txt'], cwd=work).returncode == 1
    # The cursor changes every 20 ticks, a third of a second. It stands at 27 or
    # so when the script is on time; a stop of 20 ticks would show the other state.
    lines = 'wait 20\ntype nowhere\nkey Enter\nwait 2\n%swait 1\npicture {0}-1.ppm\nwait 19\npicture {0}-2.ppm\n'
    for name, stop in ('steady', ''), ('late', 'stall 335\n'):
        (work / 'menu.txt').write_text((lines % stop).format(name))
        subprocess.run([program, '--rehearse', 'menu.txt', '--saves', 'saves'], cwd=work, check=True, capture_output=True)
    steady, late = ([(work / ('%s-%d.ppm' % (name, n))).read_bytes() for n in (1, 2)] for name in ('steady', 'late'))
    assert steady[0] != steady[1], 'the cursor does not blink'
    assert steady == late, 'the pictures depend on the time that a step takes'
