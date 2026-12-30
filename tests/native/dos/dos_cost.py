"""How many cycles of DOSBox a routine of the original takes, under the
emulator of tools/dune2_port_emu.py: one for each instruction, and one for each
step of a string instruction with REP. time_probe.py measured the same in
DOSBox itself."""
from unicorn import UC_HOOK_CODE


class Cost:
    def __init__(self, machine):
        self.count, self.last, self.rep, self.reps = 0, None, False, {}
        machine.uc.hook_add(UC_HOOK_CODE, self._code)

    def _code(self, uc, address, _size, _user):
        self.count += 1
        if address == self.last:
            return
        if self.rep:
            self.count -= 1     # the emulator comes once more when CX is 0
        self.last, self.rep = address, self.reps.get(address)
        if self.rep is None:
            self.rep = self.reps[address] = uc.mem_read(address, 1)[0] in (0xf2, 0xf3)

    def start(self):
        self.count, self.last, self.rep = 0, None, False
