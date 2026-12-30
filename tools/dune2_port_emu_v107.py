"""dune2_port_emu.Machine for DUNE2.EXE v1.07.

The port's checks run routines of the original under an 8086 emulator;
dune2_port_emu.py loads v1.0. This class loads v1.07: the file that
tools/dune2_v107_files.py makes with Westwood's patch, and the map of the
identical relink, build/original/v107/DUNE2.MAP. Both come from
make original.

  m = Machine()          as dune2_port_emu.Machine
"""
import dune2_port_emu as emu
import dune2_reference
import dune2_version

VERSION = dune2_version.get('v107')
MAP = emu.ROOT / 'build/original/v107/DUNE2.MAP'


def missing():
    """What make original has not made yet."""
    return [str(path) for path in (VERSION.reference_path(), MAP) if not path.is_file()]


class Machine(emu.Machine):
    def __init__(self, exe=None, map=None, load=emu.LOAD):
        VERSION.read(exe)                       # the SHA-256 of v1.07
        path = VERSION.reference_path(exe)
        # The v1.0 class takes only the v1.0 reference: name this file as the
        # one for the time of its set-up.
        saved = dune2_reference.reference_file, dune2_reference.ORIGINAL
        dune2_reference.reference_file, dune2_reference.ORIGINAL = lambda given: given, VERSION.pin
        try:
            super().__init__(path, map or MAP, load)
        finally:
            dune2_reference.reference_file, dune2_reference.ORIGINAL = saved


def overlay_machine(map=MAP, **arguments):
    """OverlayMachine (dune2_port_emu_overlay) with v1.07 and its overlays."""
    from dune2_port_emu_overlay import OverlayMachine
    VERSION.read(None)
    saved = dune2_reference.reference_file, dune2_reference.ORIGINAL
    dune2_reference.reference_file, dune2_reference.ORIGINAL = lambda given: given, VERSION.pin
    try:
        return OverlayMachine(VERSION.reference_path(None), str(map), **arguments)
    finally:
        dune2_reference.reference_file, dune2_reference.ORIGINAL = saved
