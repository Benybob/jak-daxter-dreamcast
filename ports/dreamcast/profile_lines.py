"""Source lines of one function's samples in a level_trip.py profile (AI-assisted), ISC.

    python profile_lines.py build/trip/dc_level_profile_pcs.bin dc_level_models_draw [--elf jak-dc-level-play.elf]

level_trip.py --time-from dumps the sampling profiler's 32-byte pc buckets
(level_draw.c, dc_level_profile_pcs). This lists the buckets inside the named
function, heaviest first, with each bucket's first source line (addr2line) and
its share of all samples.
"""
import argparse
import struct
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parents[3] / 'dc-sdk/sh-elf/bin'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('pcs', type=Path)
    parser.add_argument('function')
    parser.add_argument('--elf', type=Path, default=HERE / 'jak-dc-level-play.elf')
    parser.add_argument('--top', type=int, default=25)
    parser.add_argument('--leaves', action='store_true',
                        help='the samples of leaves (mem*, --caller-of) it called, by return address')
    args = parser.parse_args()
    start = size = None
    for line in subprocess.check_output([str(TOOLS / 'sh-elf-nm.exe'), '-S', str(args.elf)], text=True).splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3].lstrip('_') == args.function:
            start, size = int(parts[0], 16), int(parts[1], 16)
    if start is None:
        raise SystemExit(f'{args.function} is not in {args.elf}')
    data = args.pcs.read_bytes()
    total = sum(struct.unpack_from('<2048I', data, 8192))
    rows = []
    for i in range(2048):
        key, count = struct.unpack_from('<I', data, 4 * i)[0], struct.unpack_from('<I', data, 8192 + 4 * i)[0]
        pc = (key << 5) & 0xffffffff
        if key and count and bool(key >> 31) == args.leaves and start <= pc + 31 and pc < start + size:
            rows.append((count, max(pc, start)))
    rows.sort(reverse=True)
    rows = rows[:args.top]
    print(f'{args.function}: {sum(c for c, _ in rows)} of {total} samples in its top {len(rows)} buckets')
    for count, pc in rows:
        where = subprocess.check_output([str(TOOLS / 'sh-elf-addr2line.exe'), '-e', str(args.elf), f'{pc:#x}'],
                                        text=True).strip()
        file, _, line = where.rpartition(':')
        print(f'  {100 * count / total:5.2f}%  {pc:#010x}  {Path(file).name}:{line}')


if __name__ == '__main__':
    main()
