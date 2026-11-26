"""A reference model of Jak 1's music sequencer (AI-assisted), ISC.

    python music_seq.py <MUS> [--flava N] [--seconds S] [--events]

A music bank (.MUS) is a 989snd SBv2 bank: programs of tones, SPU ADPCM
samples, and a MIDI chunk holding one 'MID ' track or an 'MMID' set of
segments that an AME script switches between (game/sound/989snd/
midi_handler.cpp, ame_handler.cpp). This is those two classes in Python,
line for line where it matters: the 240 Hz tick and its integer error
terms, running status, the 0x75 AME system message, mute groups, and
register 0, which the overlord sets to the level's flava every frame
(overlord/jak1/srpc.cpp RPC_Player).

It plays no sound. It prints what the player would key, so the converter
can report each bank's polyphony and the Dreamcast player (level_music.c)
can be checked against it note for note.
"""
import argparse
import struct
import sys
from pathlib import Path

TICK_HZ = 240
MICS_PER_TICK = 1000000 // TICK_HZ


def cdiv(a, b):
    """C integer division (toward zero)."""
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def chunks(data):
    """The 989snd file directory: (offset, size) per chunk (loader.cpp FileAttributes)."""
    kind, count = struct.unpack_from('<II', data, 0)
    if kind not in (1, 3):
        raise ValueError(f'file type {kind}')
    return [struct.unpack_from('<II', data, 8 + 8 * i) for i in range(count)]


class Bank:
    """The SBv2 tables: sounds, programs, tones (loader.cpp MusicBank::ReadBank)."""

    def __init__(self, data):
        where = chunks(data)
        if len(where) != 3:
            raise ValueError('SBv2 without a MIDI chunk')
        b = data[where[0][0]:where[0][0] + where[0][1]]
        if b[:4] != b'SBv2':
            raise ValueError('not SBv2')
        self.samples_at, self.samples_size = where[1]
        nsounds, nprogs, ntones, nvags = struct.unpack_from('<hhhh', b, 20)
        first_sound, first_prog, first_tone = struct.unpack_from('<III', b, 28)
        self.sounds = []
        for i in range(nsounds):
            kind, _, _, midi_id, vol, repeats, group, pan, index, flags, _ = struct.unpack_from(
                '<iIIihbbhbBI', b, first_sound + 28 * i)
            self.sounds.append(dict(type=kind, midi_id=midi_id, vol=vol, repeats=repeats, group=group, pan=pan))
        self.progs = []
        for i in range(nprogs):
            count, vol, pan, first = struct.unpack_from('<bbhI', b, first_prog + 8 * i)
            tones = []
            for k in range(count):
                (prio, tvol, note, fine, tpan, lo, hi, pbl, pbh, adsr1, adsr2, flags,
                 offset) = struct.unpack_from('<bbbbhbbbbHHHI', b, first + 24 * k)
                tones.append(dict(priority=prio, vol=tvol, note=note, fine=fine, pan=tpan, low=lo, high=hi,
                                  pb_low=pbl, pb_high=pbh, adsr1=adsr1, adsr2=adsr2, flags=flags, offset=offset))
            self.progs.append(dict(vol=vol, pan=pan, tones=tones))
        m = data[where[2][0]:where[2][0] + where[2][1]]
        self.midi_chunk = m
        self.midi_at = struct.unpack_from('<I', m, 8)[0]
        mm = m[self.midi_at:]
        self.kind = mm[:4]
        self.segments = []  # (offset of the MID header inside the chunk, handle)
        if self.kind == b'MID ':
            self.segments.append((self.midi_at, 0x01000000))
            self.midi_id = struct.unpack_from('<I', mm, 8)[0]
        elif self.kind == b'MMID':
            count = struct.unpack_from('<b', mm, 7)[0]
            self.midi_id = struct.unpack_from('<I', mm, 8)[0]
            for i in range(count):
                off = struct.unpack_from('<I', mm, 16 + 4 * i)[0]
                handle = struct.unpack_from('<I', mm, off + 40)[0]
                self.segments.append((self.midi_at + off, handle))
        else:
            raise ValueError(f'MIDI chunk starts {mm[:4]!r}')

    def header(self, seg):
        """A MID header: data start (absolute in the chunk), tempo, PPQ (loader.cpp ReadMidi)."""
        at = self.segments[seg][0]
        start, = struct.unpack_from('<I', self.midi_chunk, at + 24)
        tempo, ppq = struct.unpack_from('<Ii', self.midi_chunk, at + 32)
        return at + start, tempo, ppq


class Track:
    """MidiHandler: one MIDI stream."""

    def __init__(self, player, seg, repeats):
        self.p = player
        self.seg = seg
        self.start, self.tempo, self.ppq = player.bank.header(seg)
        self.ptr = self.start
        self.status = 0
        self.repeats = repeats
        self.mute = [False] * 16
        self.chanvol = [0x7f] * 16
        self.chanpan = [0] * 16
        self.programs = [0] * 16
        self.bend = [0] * 16
        self.time = 0
        self.tickerror = 0
        self.tickdelta = 0
        self.ppt = 0
        self.countdown = 0
        self.get_delta = True
        self.complete = False

    def byte(self, k=0):
        return self.p.bank.midi_chunk[self.ptr + k]

    def vlq(self):
        m, p = self.p.bank.midi_chunk, self.ptr
        out = m[p] & 0x7f
        n = 1
        while m[p] & 0x80:
            p += 1
            n += 1
            out = (out << 7) + (m[p] & 0x7f)
        return n, out

    def new_delta(self):
        n, delta = self.vlq()
        self.ptr += n
        self.time += delta
        self.ppt = cdiv(100 * MICS_PER_TICK, cdiv(self.tempo, self.ppq))
        self.tickdelta = 100 * delta + self.tickerror
        if self.tickdelta < 0 or self.tickdelta < cdiv(self.ppt, 2):
            self.tickerror = self.tickdelta
            self.tickdelta = 0
        if self.tickdelta != 0:
            self.countdown = cdiv(cdiv(cdiv(self.tickdelta, 100) * self.tempo, self.ppq) - 1 + MICS_PER_TICK,
                                  MICS_PER_TICK)
            self.tickerror = self.tickdelta - self.ppt * self.countdown

    def step(self):
        if self.get_delta:
            self.new_delta()
            self.get_delta = False
        else:
            self.countdown -= 1
        while not self.countdown and not self.complete:
            if self.byte() & 0x80:
                self.status = self.byte()
                self.ptr += 1
            hi, ch = self.status >> 4, self.status & 15
            if hi == 0x8:
                self.p.note_off(self, ch, self.byte())
                self.ptr += 2
            elif hi == 0x9:
                note, vel = self.byte(), self.byte(1)
                if vel == 0:
                    self.p.note_off(self, ch, note)
                elif not self.mute[ch]:
                    self.p.note_on(self, ch, note, vel)
                self.ptr += 2
            elif hi == 0xB:
                ctl, val = self.byte(), self.byte(1)
                if ctl == 7:
                    self.chanvol[ch] = val
                elif ctl == 10:
                    self.chanpan[ch] = 90 * (val - 64) // 63 if val >= 64 else 90 * val // 64 + 270
                else:
                    raise ValueError(f'controller {ctl}')
                self.ptr += 2
            elif hi == 0xD:
                self.p.note_off(self, ch, self.byte())  # 989snd keys off on channel pressure
                self.ptr += 1
            elif hi == 0xC:
                self.programs[ch] = self.byte()
                self.ptr += 1
            elif hi == 0xE:
                self.bend[ch] = 0xffff * ((self.byte() & 0x7f) | ((self.byte(1) & 0x7f) << 7)) // 0x3fff + 0x8000
                self.p.events.append((self.p.tick, 'bend', self.seg, ch, self.bend[ch]))
                self.ptr += 2
            elif self.status == 0xFF:
                kind, length = self.byte(), self.byte(1)
                if kind == 0x2f:
                    self.ptr = self.start
                    self.repeats -= 1
                    if self.repeats == 0:
                        self.complete = True
                    if self.repeats < 0:
                        self.repeats = 0
                    self.p.events.append((self.p.tick, 'loop', self.seg))
                else:
                    if kind == 0x51:
                        self.tempo = (self.byte(2) << 16) | (self.byte(3) << 8) | self.byte(4)
                        self.ppt = cdiv(100 * MICS_PER_TICK, cdiv(self.tempo, self.ppq))
                    self.ptr += length + 2
            elif self.status == 0xF0:
                if self.byte() != 0x75:
                    raise ValueError(f'system message {self.byte():#x}')
                self.ptr += 1
                if self.p.ame is None:
                    raise ValueError('AME message outside an MMID')
                cont, self.ptr = self.p.ame.run(self, self.ptr)
                if not cont:
                    self.complete = True
            else:
                raise ValueError(f'status {self.status:#x} at {self.ptr}')
            self.new_delta()
        return self.complete


class Ame:
    """AmeHandler: segments, registers, groups and macros."""

    def __init__(self, player):
        self.p = player
        self.register = [0] * 16
        self.groups = [dict(basis=0, channels=[]) for _ in range(16)]
        self.macro = [0] * 16
        self.tracks = {}

    def start_segment(self, i):
        if i in self.tracks:
            return
        if i < 0 or i >= len(self.p.bank.segments):
            raise ValueError(f'segment {i}')
        kind = (self.p.bank.segments[i][1] >> 24) & 0xf
        if kind in (1, 3):
            self.tracks[i] = Track(self.p, i, self.p.sound['repeats'])
            self.p.events.append((self.p.tick, 'segment', i))

    def stop_segment(self, i):
        if i in self.tracks:
            self.p.stop_track(self.tracks[i])

    def run(self, midi, s):
        m = self.p.bank.midi_chunk
        skip, done, cont = 0, False, True
        excite = self.p.excite
        while not done:
            op = m[s]
            s += 1
            if op in (0x4, 0x5, 0xB, 0xF):
                if op == 0x4:
                    if skip == 1:
                        skip = 2
                elif op == 0x5:
                    if skip == 2:
                        skip = 0
                elif op == 0xB:
                    self.macro[m[s]] = s + 1
                    while m[s] != 0xf7:
                        s += 1
                    s += 1
                else:
                    if skip:
                        while m[s] != 0x7f:
                            s += 1
                        s += 1
                        if skip == 1:
                            skip = 0
                    else:
                        group = m[s]
                        self.groups[group]['basis'] = m[s + 1]
                        s += 2
                        chans = []
                        while m[s] != 0xf7:
                            chans.append((m[s], m[s + 1], m[s + 2]))
                            s += 3
                        self.groups[group]['channels'] = chans
                        s += 1
            else:
                size = {0x0: 1, 0x1: 1, 0x2: 1, 0x3: 1, 0x6: 2, 0x7: 2, 0xC: 1, 0xD: 1, 0xE: 1,
                        0x10: 1, 0x11: 1, 0x12: 1, 0x13: 2, 0x14: 1, 0x15: 1, 0x16: 2}.get(op)
                if size is None:
                    raise ValueError(f'AME op {op:#x}')
                if skip:
                    if skip == 1:
                        skip = 0
                else:
                    a = m[s]
                    b = m[s + 1] if size == 2 else 0
                    if op == 0x0:
                        if excite <= a + 1:
                            skip = 1
                    elif op == 0x1:
                        if excite != a + 1:
                            skip = 1
                    elif op == 0x2:
                        if excite > a + 1:
                            skip = 1
                    elif op == 0x3:
                        self.stop_segment(a)
                    elif op == 0x6:
                        if self.register[a] > b - 1:
                            skip = 1
                    elif op == 0x7:
                        if self.register[a] < b + 1:
                            skip = 1
                    elif op == 0xC:
                        sub, _ = self.run(midi, self.macro[a])
                        if not sub:
                            cont, done = False, True
                    elif op == 0xD:
                        cont, done = False, True
                        self.start_segment(self.register[a] - 1)
                    elif op == 0xE:
                        self.start_segment(self.register[a] - 1)
                    elif op == 0x10:
                        g = self.groups[a]
                        comp = excite if g['basis'] == 0 else self.register[g['basis'] - 1]
                        for ch, lo, hi in g['channels']:
                            lo, hi = lo - 256 if lo > 127 else lo, hi - 256 if hi > 127 else hi  # s8 in 989snd
                            midi.mute[ch] = comp < lo or comp > hi
                    elif op == 0x11:
                        cont, done = False, True
                        self.start_segment(a)
                    elif op == 0x12:
                        self.start_segment(a)
                    elif op == 0x13:
                        self.register[a] = b
                    elif op == 0x14:
                        if self.register[a] < 0x7f:
                            self.register[a] += 1
                    elif op == 0x15:
                        if self.register[a] > 0:
                            self.register[a] -= 1
                    elif op == 0x16:
                        if self.register[a] != b:
                            skip = 1
                s += size
            if m[s] == 0xf7:
                s += 1
                done = True
        return cont, s


class Player:
    """One music sound (id 666): a Track for 'MID ', an Ame for 'MMID'."""

    def __init__(self, bank, flava=0, excite=0):
        self.bank = bank
        self.sound = bank.sounds[0]
        self.excite = excite
        self.tick = 0
        self.events = []
        self.held = {}  # (track seg, channel, note) -> count
        self.peak = 0
        if self.sound['type'] == 4:
            self.ame = None
            self.tracks = {0: Track(self, 0, self.sound['repeats'])}
        elif self.sound['type'] == 5:
            self.ame = Ame(self)
            self.ame.register[0] = flava
            self.ame.start_segment(0)
            self.tracks = self.ame.tracks
        else:
            raise ValueError(f'music sound type {self.sound["type"]}')

    def set_flava(self, flava):
        if self.ame:
            self.ame.register[0] = flava

    def note_on(self, track, ch, note, vel):
        prog = self.bank.progs[track.programs[ch]]
        keyed = [i for i, t in enumerate(prog['tones']) if t['low'] <= note <= t['high']]
        self.events.append((self.tick, 'on', track.seg, ch, note, vel, track.programs[ch], len(keyed)))
        k = (track.seg, ch, note)
        self.held[k] = self.held.get(k, 0) + len(keyed)
        self.peak = max(self.peak, sum(self.held.values()))

    def note_off(self, track, ch, note):
        self.events.append((self.tick, 'off', track.seg, ch, note))
        self.held.pop((track.seg, ch, note), None)

    def stop_track(self, track):
        track.complete = True
        for k in [k for k in self.held if k[0] == track.seg]:
            del self.held[k]

    def run_tick(self):
        for seg in list(self.tracks):
            if self.tracks[seg].step():
                self.stop_track(self.tracks[seg])
                del self.tracks[seg]
        self.tick += 1
        return bool(self.tracks)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('banks', nargs='+', type=Path)
    ap.add_argument('--flava', type=int, default=0)
    ap.add_argument('--seconds', type=float, default=120)
    ap.add_argument('--events', action='store_true')
    args = ap.parse_args()
    for path in args.banks:
        if path.stem.upper() == 'TWEAKVAL':
            continue
        bank = Bank(path.read_bytes())
        p = Player(bank, args.flava)
        error = ''
        try:
            for _ in range(int(args.seconds * TICK_HZ)):
                if not p.run_tick():
                    break
        except (ValueError, IndexError) as e:
            error = f' ERROR {e} at tick {p.tick}'
        ons = [e for e in p.events if e[1] == 'on']
        segs = sorted({e[2] for e in p.events if e[1] == 'segment'})
        tones = max((len(pr['tones']) for pr in bank.progs), default=0)
        print(f'{path.stem:9} {bank.kind.decode()} segments {len(bank.segments)} started {segs} '
              f'notes {len(ons)} keyed tones {sum(e[7] for e in ons)} peak held {p.peak} '
              f'max tones/prog {tones} ticks {p.tick}{error}')
        if args.events:
            for e in p.events:
                print(' ', e)


if __name__ == '__main__':
    sys.exit(main())
