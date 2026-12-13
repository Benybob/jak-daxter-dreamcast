"""Build the disc's game text with the PC menus' extra lines (AI-assisted), ISC.

    python make_game_text.py ISO_TEXT/0COMMON.TXT --custom \
        ../../game/assets/jak1/text/game_custom_text_en-US.json \
        --out build/level-disc/TEXT/0COMMON.TXT

The game runs the PC port's menus (goal_src/jak1/pc/progress-pc.gc), which
name lines the retail text does not have, such as DISABLE AUTO-SAVE (#x100e);
lookup-text! draws those as "UNKNOWN ID n". This reads the retail text (a v2
object: {0xffffffff, link length, 2}, the link table, then the words of a
game-text-info: type, length, language-id, group-name, then (id, string)
pairs sorted by id), adds each custom line whose id the retail file lacks, and
writes it back the way goalc's compile_text does (DataObjectGenerator
generate_v2). Retail lines are kept as they are, even where the custom file
rewords them. Rebuilt with nothing added, the output equals the input byte for
byte (checked on every run).

The memory-card messages name the PS2 card and its slot; here the save is on
the VMU in controller A (vmu_save.c), so those words are replaced (VMU
IN CONTROLLER A); the slot number the game formats in is then unused. \x03
is the font's unbreakable space.

The Jak 1 font has no accented capitals outside its escape codes, so accents
are dropped (PORTUGUES); they occur only in language names.

The output is derived from the owner's disc and stays under build/.
"""
import argparse
import json
from pathlib import Path
import struct
import unicodedata


def read_text(blob):
    tag, link_len, version = struct.unpack_from('<III', blob, 0)
    if tag != 0xffffffff or version != 2:
        raise ValueError('not a v2 object')
    data = blob[link_len:]
    word = lambda off: struct.unpack_from('<I', data, off)[0]

    def string(ptr):  # the word holds the byte offset of the string's length
        n = word(ptr)
        return data[ptr + 4:ptr + 4 + n].decode('latin-1')

    count, lang = word(4), word(8)
    group = string(word(12))
    lines = {word(16 + 8 * i): string(word(20 + 8 * i)) for i in range(count)}
    return lang, group, lines


def vli(value, out):
    while value > 255:
        out.append(255)
        value -= 255
    out += bytes([255, 0]) if value == 255 else bytes([value])


def better_vli(value, out):
    n = 4 if value > 0xffffff else 3 if value > 0xffff else 2 if value > 0xff else 1
    b = value.to_bytes(4, 'little')
    out.append(b[0] | (n - 1))
    out += b[1:n]


def write_text(lang, group, lines):
    words, ptrs, types, pool = [], [], {}, {}

    def type_tag(name):
        types.setdefault(name, []).append(len(words))
        words.append(0)

    def pooled(s):
        pool.setdefault(s, []).append(len(words))
        words.append(0)

    type_tag('game-text-info')
    words += [len(lines), lang]
    pooled(group)
    for i in sorted(lines):
        words.append(i)
        pooled(lines[i])
    for s in sorted(pool, key=lambda s: s.encode('latin-1')):  # std::map order
        while len(words) % 4:
            words.append(0)
        type_tag('string')
        target = len(words)
        raw = s.encode('latin-1')
        words.append(len(raw))
        raw += b'\0' * (4 - len(raw) % 4)
        words += struct.unpack('<%dI' % (len(raw) // 4), raw)
        ptrs += [(src, target * 4) for src in pool[s]]

    link = bytearray()
    ptrs.sort()
    i, last = 0, 0
    while i < len(ptrs):
        src, dst = ptrs[i]
        vli(src - last, link)
        words[src] = dst
        run = 1
        while i + 1 < len(ptrs) and ptrs[i + 1][0] == ptrs[i][0] + 1:
            i += 1
            words[ptrs[i][0]] = ptrs[i][1]
            run += 1
        last = ptrs[i][0] + 1
        vli(run, link)
        i += 1
    vli(0, link)
    for name in sorted(types):
        link += b'\x80' + name.encode() + b'\0'
        prev = 0
        for x in sorted(types[name]):
            better_vli((x - prev) * 4, link)
            words[x] = 0xffffffff
            prev = x
        link.append(0)
    vli(0, link)
    while (len(link) + 12) % 64:
        link.append(0)
    out = struct.pack('<III', 0xffffffff, 12 + len(link), 2) + bytes(link)
    out += struct.pack('<%dI' % len(words), *words)
    return out + b'\0' * (-len(out) % 16)


CARD = 'MEMORY\x03CARD\x03(PS2)'
SLOT = 'MEMORY\x03CARD\x03SLOT\x03~D'
DREAMCAST = ((CARD + ' INSERTED IN ' + SLOT, 'VMU IN CONTROLLER\x03A'),
             (CARD + ' IN ' + SLOT, 'VMU IN CONTROLLER\x03A'),
             (CARD, 'VMU'))


def dreamcast_words(lines):
    changed = 0
    for i, v in lines.items():
        w = v
        for a, b in DREAMCAST:
            w = w.replace(a, b)
        if w != v:
            lines[i] = w
            changed += 1
    return changed


def plain(s):
    s = unicodedata.normalize('NFKD', s)
    s = ''.join(c for c in s if not unicodedata.combining(c))
    bad = [c for c in s if ord(c) > 126]
    if bad:
        raise ValueError('no glyph for %r in %r' % (bad, s))
    return s


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('retail', type=Path)
    ap.add_argument('--custom', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    blob = a.retail.read_bytes()
    lang, group, lines = read_text(blob)
    if write_text(lang, group, lines) != blob:
        raise SystemExit('rebuilding the retail text did not give the same bytes')
    custom = json.loads(a.custom.read_text(encoding='utf-8'))
    added = {int(k, 16): plain(v) for k, v in custom.items() if not k.startswith('_') and int(k, 16) not in lines}
    lines.update(added)
    worded = dreamcast_words(lines)
    out = write_text(lang, group, lines)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_bytes(out)
    print('%s: %d retail lines, %d added, %d reworded for the VMU, %d -> %d bytes'
          % (a.out, len(lines) - len(added), len(added), worded, len(blob), len(out)))


if __name__ == '__main__':
    main()
