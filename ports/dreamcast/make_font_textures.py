"""Pack the game's font for the level ELF's HUD and menus (AI-assisted), ISC.

    python make_font_textures.py TEXTURE_PNGS --out build/level-disc/GEYSER/FONTS.DSK

TEXTURE_PNGS is the decompiler's texture export (save_texture_pngs); its
gamefontnew page has the four font images: ascii.12lo, ascii.12hi,
ascii.24lo, ascii.24hi. On the PS2 they share VRAM as the low and high
nibbles of one 8-bit page; each is white with one 10-level alpha ramp (128
full). Here each is a 4-bit paletted, twiddled PVR texture, and the 16-entry
palette (ARGB8888, white, alpha doubled as the GS's 128 is full) is shared.

FNT1 file: 'FNT1', u32 count (4), 16 palette words, then count 16-byte entries
  u16 width, u16 height, u32 offset, u32 bytes, u32 reserved
in the order 12lo 12hi 24lo 24hi, then the texel data (32-byte aligned).

The output is derived from the owner's disc and stays under build/.
"""
import argparse
from pathlib import Path
import struct

from make_sprite_textures import twiddle

NAMES = ('ascii.12lo', 'ascii.12hi', 'ascii.24lo', 'ascii.24hi')


def pal4(image, levels):
    w, h = image.size
    px = image.convert('RGBA').load()
    nibbles = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            nibbles[twiddle(x, y, w, h)] = levels.index(px[x, y][3])
    out = bytearray(w * h // 2)
    for i in range(0, w * h, 2):
        out[i // 2] = nibbles[i] | nibbles[i + 1] << 4
    return bytes(out)


def build(png_dir):
    from PIL import Image
    images = [Image.open(Path(png_dir) / 'gamefontnew' / (n + '.png')) for n in NAMES]
    levels = sorted({a for im in images for (_, (_, _, _, a)) in im.convert('RGBA').getcolors(1 << 20)})
    if len(levels) > 16:
        raise SystemExit('font has %d alpha levels, more than a 4-bit palette' % len(levels))
    levels += [0] * (16 - len(levels))
    palette = [min(255, 2 * a) << 24 | 0xffffff for a in levels]
    blobs = [pal4(im, levels) for im in images]
    at = (8 + 64 + 16 * len(blobs) + 31) & ~31
    head = bytearray(b'FNT1' + struct.pack('<I', len(blobs)) + struct.pack('<16I', *palette))
    body = bytearray()
    for im, blob in zip(images, blobs):
        head += struct.pack('<HHIII', im.size[0], im.size[1], at + len(body), len(blob), 0)
        body += blob + bytes((-len(blob)) & 31)
    head += bytes(at - len(head))
    return bytes(head + body)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('pngs', type=Path)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    data = build(a.pngs)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_bytes(data)
    print('%s: %d bytes' % (a.out, len(data)))


if __name__ == '__main__':
    main()
