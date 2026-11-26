"""The SPU2 ADSR envelope, sampled for the Dreamcast players (AI-assisted), ISC.

game/sound/common/envelope.cpp steps a voice's envelope once per 48 kHz
sample. Stepping 16-24 voices that way would cost the SH-4 more than it has,
so the converters run the same arithmetic here, step event by step event,
and store the level every PERIOD samples: one table from key-on (attack,
decay, sustain) and one release from full level. A player reads its place in
the table; a key-off finds the release entry at or below the current level
and continues from there (the release is autonomous, so starting it lower is
the same curve later on).
"""
RATE = 48000
PERIOD = 800          # samples per entry: 1/60 s, four of the players' 240 Hz ticks
MAX_ENTRIES = 1024    # 17 s; the last entry is held after that
MAX_LEVEL = 0x7fff


def _bits(adsr1, adsr2):
    reg = (adsr2 << 16) | adsr1
    f = lambda lo, n: (reg >> lo) & ((1 << n) - 1)
    return dict(sustain_exp=f(31, 1), sustain_decr=f(30, 1), sustain_shift=f(24, 5), sustain_step=f(22, 2),
                release_exp=f(21, 1), release_shift=f(16, 5), attack_exp=f(15, 1), attack_shift=f(10, 5),
                attack_step=f(8, 2), decay_shift=f(4, 4), sustain_level=f(0, 4))


class _Env:
    """envelope.cpp Envelope::Step, with ADSR::Run's phase changes."""

    def __init__(self, r):
        self.r = r
        self.level = 0
        self.counter = 0
        self.phase = 'stopped'

    def settings(self):
        r = self.r
        if self.phase == 'attack':
            self.exp, self.dec, self.shift, self.step, self.target = r['attack_exp'], 0, r['attack_shift'], 7 - r['attack_step'], MAX_LEVEL
        elif self.phase == 'decay':
            self.exp, self.dec, self.shift, self.step, self.target = 1, 1, r['decay_shift'], -8, (r['sustain_level'] + 1) << 11
        elif self.phase == 'sustain':
            self.exp, self.dec, self.shift = r['sustain_exp'], r['sustain_decr'], r['sustain_shift']
            self.step = -8 + r['sustain_step'] if self.dec else 7 - r['sustain_step']
            self.target = 0
        elif self.phase == 'release':
            self.exp, self.dec, self.shift, self.step, self.target = r['release_exp'], 1, r['release_shift'], -8, 0

    def start(self, phase, level):
        self.phase, self.level, self.counter = phase, level, 0
        self.settings()

    def run(self, samples):
        """Advance `samples` samples, jumping from one level change to the next."""
        while samples > 0 and self.phase != 'stopped':
            cstep = 0x800000
            if self.shift - 11 > 0:
                cstep >>= self.shift - 11
            step = self.step << max(0, 11 - self.shift)
            step = ((step + 0x8000) & 0xffff) - 0x8000  # s16
            if self.exp:
                if not self.dec and self.level > 0x6000:
                    cstep >>= 2
                if self.dec:
                    step = ((step * self.level) >> 15)
                    step = ((step + 0x8000) & 0xffff) - 0x8000
            if cstep == 0:
                return
            need = -(-(0x800000 - self.counter) // cstep)  # samples until the counter overflows
            if need > samples:
                self.counter += cstep * samples
                return
            samples -= need
            self.counter = 0
            self.level = min(max(self.level + step, 0), MAX_LEVEL)
            if self.phase == 'sustain':
                continue
            if (not self.dec and self.level >= self.target) or (self.dec and self.level <= self.target):
                self.phase = {'attack': 'decay', 'decay': 'sustain', 'release': 'stopped'}[self.phase]
                self.settings()


def tables(adsr1, adsr2):
    """(key-on table, release table): levels 0..0x7fff every PERIOD samples, trailing repeats cut."""
    r = _bits(adsr1, adsr2)
    out = []
    for phase, level in (('attack', 0), ('release', MAX_LEVEL)):
        e = _Env(r)
        e.start(phase, level)
        t = [e.level if phase == 'release' else 0]
        while len(t) < MAX_ENTRIES and e.phase != 'stopped':
            e.run(PERIOD)
            t.append(e.level)
        if e.phase == 'stopped' or phase == 'release':
            t.append(0) if t[-1] else None
        while len(t) > 1 and t[-1] == t[-2]:
            t.pop()
        out.append(t)
    return out
