"""Convert a retail Jak 1 SFX bank (.SBK) into a Dreamcast bank (.DSB) (AI-assisted), ISC.

    python make_sound_bank.py <SBK> [<SBK>...] --out build/level-disc/SFX

A Jak 1 bank is SBlk version 1: sounds, each a run of 40-byte grains, and
SPU ADPCM samples. Across the 25 retail banks the grains are TONE (3,681)
and RAND_PLAY (49) and nothing else, so a .DSB keeps exactly those: the
level_sfx.c player plays a sound's tones, each after its grain's delay, and
RAND_PLAY picks one of the following runs (989snd sfxgrain.cpp).

Each tone's sample runs from its offset to the first SPU block with the end
flag; a repeat flag on that block loops it back to the last loop-start block
(vag_adpcm.decode_vag). The PCM is re-encoded as AICA 4-bit ADPCM
(vag_adpcm.encode_aica), one sample per distinct offset.

.DSB, little-endian:
  header (48)  'DSB1', counts of sounds, grains, samples, AICA bytes,
               offsets of sounds, grains, samples, names, AICA data, then
               the envelope count and offset
  sounds (16)  vol s8, group s8, pan s16, first grain u16, grains u8,
               instance limit s8, flags u16, pad u16, falloff u32 (the name
               table's word: fo_min 14 bits, fo_max 14, curve 4)
  grains (16)  type u8 (1 tone, 25 rand-play), vol s8, pan s16, delay s32,
               centre note s8, centre fine s8, sample u16 (a tone's) or
               run length (rand-play), pitch-bend low s8, high s8, tone
               envelope u16 (the retail tone flags are all 0); a
               rand-play's option count is in pan
  samples (16) AICA offset u32, length in samples u32, loop start u32
               (0xffffffff: none), rate divisor u32 (fit(): a sample too
               long for one channel is stored at 1/k the rate)
  names (16)   each sound's 16-byte name, in sound order
  envelopes (16) as in a .DMB (make_music_bank.py): each tone ADSR as a
               key-on and a release table (adsr_table.py), offsets from
               the start of the file
  AICA data    each sample 32-byte aligned
"""
import argparse
import os
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sbk_bank  # noqa: E402
import adsr_table  # noqa: E402
import vag_adpcm  # noqa: E402

TONE, TONE2, RAND_PLAY = 1, 9, 25
GRAIN_BYTES = 0x28
AICA_MAX_SAMPLES = 65534  # one AICA channel's length register (KOS snd_sfx_play_ex)
NO_LOOP = 0xffffffff


def fit(pcm, loop):
    """A sample longer than one AICA channel can address, stored at 1/k the rate.

    Returns (pcm, loop, k): k consecutive samples averaged into one, the
    smallest k that fits; the player divides the playback frequency by k, so
    the pitch is the same and the whole sample plays (at less bandwidth).
    """
    k = 1
    while len(pcm) > k * AICA_MAX_SAMPLES:
        k += 1
    if k == 1:
        return pcm, loop, 1
    out = [int(sum(pcm[i:i + k]) / len(pcm[i:i + k])) for i in range(0, len(pcm), k)]
    return out, (loop // k if loop != NO_LOOP else NO_LOOP), k


def sample_span(samples, offset):
    """The SPU blocks of one tone: offset to the first block with the end flag."""
    end = offset
    while end + 16 <= len(samples):
        flags = samples[end + 1]
        end += 16
        if flags & 1:
            break
    return samples[offset:end]


def convert(path):
    data = path.read_bytes()
    bank = sbk_bank.parse_sbk(data, 20480 if path.stem.upper().startswith('COMMON') else 2048)
    block, samples = bank.program.data, bank.samples.data
    if bank.sblk.version != 1:
        raise SystemExit(f'{path}: SBlk version {bank.sblk.version}, only 1 is handled')
    count = bank.sblk.sound_count
    first_sound, first_grain = struct.unpack_from('<II', block, 28)
    if len(bank.sounds) != count:
        raise SystemExit(f'{path}: {len(bank.sounds)} names for {count} sounds')

    sounds, grains, sample_index, sample_rows, aica = [], [], {}, [], bytearray()
    env_index, env_rows, env_data = {}, [], []
    report = {'tones': 0, 'rand': 0, 'long': 0, 'loops': 0, 'skipped': 0}
    for i in range(count):
        vol, group, pan, n, limit, flags, fg = struct.unpack_from('<bbhbbHI', block, first_sound + 12 * i)
        start = len(grains)
        for k in range(n):
            g = first_grain + fg + k * GRAIN_BYTES
            kind, delay = struct.unpack_from('<Ii', block, g)
            if kind in (TONE, TONE2):
                (prio, tvol, note, fine, tpan, lo, hi, pbl, pbh, adsr1, adsr2, tflags,
                 offset) = struct.unpack_from('<bbbbhbbbbHHHI', block, g + 8)
                if offset not in sample_index:
                    span = sample_span(samples, offset)
                    pcm, info = decode(span)
                    loop = info if info is not None and info < len(pcm) else NO_LOOP
                    pcm, loop, k = fit(pcm, loop)
                    report['long'] += k > 1
                    if loop != NO_LOOP:
                        report['loops'] += 1
                    while len(aica) % 32:
                        aica.append(0)
                    sample_index[offset] = len(sample_rows)
                    sample_rows.append((len(aica), len(pcm), loop, k))
                    aica += vag_adpcm.encode_aica(pcm)
                if tflags:
                    raise SystemExit(f'{path}: tone flags {tflags:#x}; the envelope index takes their place')
                if (adsr1, adsr2) not in env_index:
                    env_index[(adsr1, adsr2)] = len(env_rows)
                    on, rel = adsr_table.tables(adsr1, adsr2)
                    env_rows.append((len(env_data), len(on), len(env_data) + len(on), len(rel)))
                    env_data += on + rel
                grains.append(struct.pack('<BbhibbHbbH', 1, tvol, tpan, delay, note, fine,
                                          sample_index[offset], pbl, pbh, env_index[(adsr1, adsr2)]))
                report['tones'] += 1
            elif kind == RAND_PLAY:
                options, run = struct.unpack_from('<hh', block, g + 8)
                grains.append(struct.pack('<BbhibbHbbH', RAND_PLAY, 0, options, delay, 0, 0, run, 0, 0, 0))
                report['rand'] += 1
            else:
                report['skipped'] += 1
        sounds.append(struct.pack('<bbhHBbHHI', vol, group, pan, start, len(grains) - start, limit, flags, 0,
                                  bank.sounds[i].falloff))
    while len(aica) % 32:
        aica.append(0)
    names = b''.join(s.name for s in bank.sounds)
    head = 48
    offsets = [head]
    for part in (sounds, grains, sample_rows):
        offsets.append(offsets[-1] + 16 * len(part))
    offsets.append(offsets[-1] + len(names))
    env_at = (offsets[-1] + 3) & ~3
    tables_at = env_at + 16 * len(env_rows)
    aica_at = (tables_at + 2 * len(env_data) + 31) & ~31
    out = bytearray(struct.pack('<4s4I5I2I', b'DSB1', count, len(grains), len(sample_rows), len(aica),
                                offsets[0], offsets[1], offsets[2], offsets[3], aica_at, len(env_rows), env_at))
    out += b''.join(sounds) + b''.join(grains)
    out += b''.join(struct.pack('<4I', a, n, loop, k) for a, n, loop, k in sample_rows)
    out += names
    out += bytes(env_at - len(out))
    out += b''.join(struct.pack('<4I', tables_at + 2 * a, an, tables_at + 2 * r, rn) for a, an, r, rn in env_rows)
    out += struct.pack(f'<{len(env_data)}H', *env_data)
    out += bytes(aica_at - len(out)) + aica
    return bytes(out), report, len(aica)


def decode(span):
    """PCM of a span and its loop start sample, or None."""
    result = vag_adpcm.decode_vag(span)
    return list(result.samples), result.loop_start if result.loop_repeat else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('banks', nargs='+', type=Path)
    parser.add_argument('--out', type=Path, default=HERE / 'build/level-disc/SFX')
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    total = 0
    for path in args.banks:
        image, report, aica = convert(path)
        (args.out / (path.stem.upper()[:8] + '.DSB')).write_bytes(image)
        total += aica
        print(f'{path.stem:10} {len(image):8} bytes, AICA {aica:8}; {report}', flush=True)
    print(f'AICA total {total}')


if __name__ == '__main__':
    main()
