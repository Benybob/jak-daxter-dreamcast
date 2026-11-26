"""Convert a retail Jak 1 music bank (.MUS) into a Dreamcast bank (.DMB) (AI-assisted), ISC.

    python make_music_bank.py <MUS> [<MUS>...] [--tweak TWEAKVAL.MUS] --out build/level-disc/MUS

A music bank is a 989snd SBv2 bank (music_seq.py reads it): one sound, the
programs of tones it plays, SPU ADPCM samples, and the MIDI chunk. A .DMB
keeps the tables the Dreamcast player (level_music.c) needs, the MIDI chunk
byte for byte, each tone's ADSR as sampled tables (adsr_table.py), and the
samples re-encoded as AICA ADPCM. TWEAKVAL.MUS's volume for the bank is
copied into the header (overlord iso_api.cpp LoadMusic, gMusicTweak).

.DMB, little-endian; every offset is from the start of the file:
  header (80)  'DMB1', sound type | vol << 8 | repeats << 16 | group << 24,
               pan, tweak, then count and offset of programs, tones,
               samples, envelopes and segments, the MIDI chunk's offset
               and size, the AICA data's offset and size, 2 pad
  programs (8) tone count u8, vol s8, pan s16, first tone u16, pad u16
  tones (16)   vol, centre note, centre fine, map low, map high, bend low,
               bend high, priority (s8 each), pan s16, sample u16,
               envelope u16, flags u16
  samples (16) as in a .DSB: AICA offset, length, loop start
               (0xffffffff: none), rate divisor (make_sound_bank.fit)
  envelopes (16) key-on table offset u32, entries u32, release table
               offset u32, entries u32; each table u16 levels, one per
               adsr_table.PERIOD samples at 48 kHz
  segments (16) MIDI data start u32, tempo u32, PPQ s32, handle u32
  envelope tables, the MIDI chunk, AICA data (32-byte aligned)
"""
import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import adsr_table  # noqa: E402
import music_seq  # noqa: E402
import vag_adpcm  # noqa: E402
from make_sound_bank import NO_LOOP, fit, sample_span  # noqa: E402

HEADER = 80


def tweaks(path):
    """TWEAKVAL.MUS: u32 count, then 16-byte records: 12 name bytes, u32 volume."""
    if not path or not path.exists():
        return {}
    data = path.read_bytes()
    count = struct.unpack_from('<I', data, 0)[0]
    out = {}
    for i in range(count):
        name = data[4 + 16 * i:16 + 16 * i].split(b'\0')[0].decode('ascii')
        out[name] = struct.unpack_from('<I', data, 16 + 16 * i)[0]
    return out


def convert(path, tweak):
    data = path.read_bytes()
    bank = music_seq.Bank(data)
    samples = data[bank.samples_at:bank.samples_at + bank.samples_size]
    sound = bank.sounds[0]
    report = {'tones': 0, 'samples': 0, 'long': 0, 'loops': 0, 'envelopes': 0}

    sample_index, sample_rows, aica = {}, [], bytearray()
    env_index, env_rows, env_data = {}, [], []
    progs, tones = [], []
    for prog in bank.progs:
        progs.append(struct.pack('<BbhHH', len(prog['tones']), prog['vol'], prog['pan'], len(tones), 0))
        for t in prog['tones']:
            offset = t['offset']
            if offset not in sample_index:
                result = vag_adpcm.decode_vag(sample_span(samples, offset))
                pcm = list(result.samples)
                loop = result.loop_start if result.loop_repeat and result.loop_start < len(pcm) else NO_LOOP
                pcm, loop, k = fit(pcm, loop)
                report['long'] += k > 1
                report['loops'] += loop != NO_LOOP
                while len(aica) % 32:
                    aica.append(0)
                sample_index[offset] = len(sample_rows)
                sample_rows.append((len(aica), len(pcm), loop, k))
                aica += vag_adpcm.encode_aica(pcm)
            key = (t['adsr1'], t['adsr2'])
            if key not in env_index:
                env_index[key] = len(env_rows)
                on, rel = adsr_table.tables(*key)
                env_rows.append((len(env_data), len(on), len(env_data) + len(on), len(rel)))
                env_data += on + rel
            tones.append(struct.pack('<bbbbbbbbhHHH', t['vol'], t['note'], t['fine'], t['low'], t['high'],
                                     t['pb_low'], t['pb_high'], t['priority'], t['pan'], sample_index[offset],
                                     env_index[key], t['flags']))
            report['tones'] += 1
    report['samples'] = len(sample_rows)
    report['envelopes'] = len(env_rows)
    while len(aica) % 32:
        aica.append(0)

    parts = [len(progs) * 8, len(tones) * 16, len(sample_rows) * 16, len(env_rows) * 16, len(bank.segments) * 16]
    at = [HEADER]
    for size in parts:
        at.append(at[-1] + size)
    env_at = at[-1]
    midi_at = env_at + 2 * len(env_data)
    midi_at = (midi_at + 3) & ~3
    aica_at = (midi_at + len(bank.midi_chunk) + 31) & ~31

    segs = []
    for i, (_, handle) in enumerate(bank.segments):
        start, tempo, ppq = bank.header(i)
        segs.append(struct.pack('<IIiI', midi_at + start, tempo, ppq, handle))
    envs = [struct.pack('<4I', env_at + 2 * a, an, env_at + 2 * r, rn) for a, an, r, rn in env_rows]
    smps = [struct.pack('<4I', a, n, loop, k) for a, n, loop, k in sample_rows]

    word1 = (sound['type'] & 0xff) | ((sound['vol'] & 0xff) << 8) | ((sound['repeats'] & 0xff) << 16) | \
        ((sound['group'] & 0xff) << 24)
    head = struct.pack('<4sIiI10I4I2I', b'DMB1', word1, sound['pan'], tweak,
                       len(progs), at[0], len(tones), at[1], len(sample_rows), at[2], len(env_rows), at[3],
                       len(segs), at[4], midi_at, len(bank.midi_chunk), aica_at, len(aica), 0, 0)
    assert len(head) == HEADER
    out = bytearray(head)
    for part in (progs, tones, smps, envs, segs):
        out += b''.join(part)
    out += struct.pack(f'<{len(env_data)}H', *env_data)
    out += bytes(midi_at - len(out)) + bank.midi_chunk
    out += bytes(aica_at - len(out)) + aica
    return bytes(out), report, len(aica)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('banks', nargs='+', type=Path)
    ap.add_argument('--tweak', type=Path, help='TWEAKVAL.MUS (default: beside the first bank)')
    ap.add_argument('--out', type=Path, default=HERE / 'build/level-disc/MUS')
    args = ap.parse_args()
    banks = [p for p in args.banks if p.stem.upper() != 'TWEAKVAL']
    table = tweaks(args.tweak or banks[0].parent / 'TWEAKVAL.MUS')
    args.out.mkdir(parents=True, exist_ok=True)
    total = 0
    for path in banks:
        name = path.stem.lower()
        # TWEAKVAL names levels (firecanyon, finalboss); the files are 8.3 (FIRECANY, FINALBOS)
        tweak = next((v for k, v in table.items() if k[:8] == name), 0x80)
        image, report, aica = convert(path, tweak)
        (args.out / (path.stem.upper()[:8] + '.DMB')).write_bytes(image)
        total = max(total, len(image))
        print(f'{path.stem:9} {len(image):8} bytes, AICA {aica:8}, tweak {tweak:#x}; {report}', flush=True)
    print(f'largest {total}')


if __name__ == '__main__':
    main()
