"""Stage one level on the play disc, every step (AI-assisted), ISC.

  python stage_level.py BEA --iso <iso_data/jak1> --export <decompiler_out/jak1> [--half 9]

For level BEA (Sentinel Beach) this:
  1. compiles its code objects (build_level_code.py; villagep-obs first for the
     levels whose warp gate or villagers use it, as Geyser Rock and the villages);
  2. builds its logic BSP and art without merc geometry
     (build_logic_bsp.py --art --strip-merc);
  3. packs both as the DGO original load-begin asks for, e.g. BEACH.DGO
     (make_level_dgo.py), its art groups apart, one file each, which
     level_logic.c loads on demand (copied to <FOLDER>/ART in step 7), and
     copies <LEVEL>.VIS to VIS/;
  4. builds its TIE instance package (tie_lods.py --textured --compact);
  5. stages its terrain sectors, cells and LEVEL.DRH over the area its tfrag
     covers (make_level_render_assets.py --large);
  6. bundles its skinned models with Jak's, Daxter's and the common pickups
     (make_skin_models.py);
  7. copies the render data to build/level-disc/<FOLDER>;
  8. builds its seams (slice_level.py) with the neighbours already staged.

Everything it reads is the owner's disc and its decompiler export; everything it
writes is under build/ (git-ignored). The DGO's name is the level's name cut to
8 characters (load-begin's *temp-string*), and the render folder is that name,
which level_dgo_rpc.c maps (TRAINING to GEYSER, the older folder).
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys

PORT = Path(__file__).resolve().parent
# nickname: (level name, export folder, needs villagep-obs)
LEVELS = {
    'TRA': ('training', 'training', True), 'VI1': ('village1', 'village1', True),
    'BEA': ('beach', 'beach', False), 'JUN': ('jungle', 'jungle', False), 'JUB': ('jungleb', 'jungleb', False),
    'MIS': ('misty', 'misty', False), 'FIC': ('firecanyon', 'firecanyon', False),
    'VI2': ('village2', 'village2', True), 'SUN': ('sunken', 'sunken', False), 'SUB': ('sunkenb', 'sunkenb', False),
    'SWA': ('swamp', 'swamp', False), 'ROL': ('rolling', 'rolling', False), 'OGR': ('ogre', 'ogre', False),
    'VI3': ('village3', 'village3', True), 'SNO': ('snow', 'snow', False), 'MAI': ('maincave', 'maincave', False),
    'DAR': ('darkcave', 'darkcave', False), 'ROB': ('robocave', 'robocave', False),
    'LAV': ('lavatube', 'lavatube', False), 'CIT': ('citadel', 'citadel', False),
    'FIN': ('finalboss', 'finalboss', False), 'TIT': ('title', 'title', False), 'INT': ('intro', 'intro', False),
}
PLAYER = ['eichar', 'sidekick']  # Jak and Daxter, in every level's bundle
COMMON = ['crate-wood', 'crate-steel', 'crate-iron', 'money', 'fuel-cell', 'buzzer',
          'fuelcell-naked']  # the HUD's and progress menu's power cell icon
# The game's seams, in level_logic.c's seams[] order: the seam of (a, b) is
# <A><B>.DGO by their nicknames (slice_level.py A B).
SEAMS = [('BEA', 'VI1'), ('CIT', 'FIN'), ('CIT', 'LAV'), ('DAR', 'MAI'), ('FIC', 'VI1'), ('FIC', 'VI2'),
         ('JUN', 'JUB'), ('JUN', 'VI1'), ('LAV', 'VI3'), ('MAI', 'ROB'), ('MAI', 'VI3'), ('MIS', 'VI1'),
         ('OGR', 'VI2'), ('OGR', 'VI3'), ('ROL', 'VI2'), ('SNO', 'VI3'), ('SUN', 'SUB'), ('SUN', 'VI2'),
         ('SWA', 'VI2'), ('TRA', 'VI1')]

# Code a level uses that the original keeps in a neighbour's DGO, resident
# beside it there; here the neighbour is only a seam, so the level carries it.
BORROWED = {
    'DAR': ['cavecrystal-light'],  # darkcave-obs drives Spider Cave's crystal lights
    # cave-trap spawns baby spiders; spider-egg's particles; Spider Cave's objects
    # for the robot cave's own actors (else each is a viewer stand-in): maincave-obs
    # (crushers, trapdoors, flame pots, elevators; its trapdoors connect to
    # cavecrystal-light's control), driller-lurker and spiderwebs
    'ROB': ['cavecrystal-light', 'maincave-obs', 'driller-lurker', 'spiderwebs',
            'baby-spider', 'mother-spider-h', 'mother-spider-egg'],
}

# Terrain window half widths (m) past the 9 m default's memory: Spider Cave's
# scaffolding shaft puts 16,841 faces in a 9 m window, more than the heap
# holds beside its cache; level_draw.c reads 4..32 from LEVEL.DRH. The draw window and
# its block cache live in the renderer slab (1.5 MiB); these keep each level under it.
HALF = {'MAI': 4.0, 'ROB': 5.0, 'VI3': 7.0, 'DAR': 8.0}


def run(args, python=sys.executable):
    print('>', ' '.join(str(a) for a in args[:4]), '...', flush=True)
    result = subprocess.run([python, *map(str, args)], cwd=PORT, capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f'{args[0]} failed:\n{(result.stdout + result.stderr)[-2000:]}')
    return result.stdout


def tfrag_area(glb):
    """The rectangle (x0, z0, x1, z1, mid y) holding 99.6% of the level's tfrag vertices."""
    data = glb.read_bytes()
    n = struct.unpack_from('<I', data, 12)[0]
    doc = json.loads(data[20:20 + n])
    binary = 20 + n + 8
    acc, views = doc['accessors'], doc['bufferViews']
    xs, ys, zs = [], [], []
    roots = [node for node in doc['nodes'] if 'tfrag' in (node.get('name') or '') and 'children' in node]
    for root in roots:
        for child in root['children']:
            node = doc['nodes'][child]
            if 'mesh' not in node:
                continue
            for prim in doc['meshes'][node['mesh']]['primitives']:
                a = acc[prim['attributes']['POSITION']]
                v = views[a['bufferView']]
                at = binary + v.get('byteOffset', 0) + a.get('byteOffset', 0)
                stride = v.get('byteStride', 12)
                for i in range(0, a['count'], 7):
                    x, y, z = struct.unpack_from('<3f', data, at + i * stride)
                    xs.append(x); ys.append(y); zs.append(z)
    if not xs:
        raise SystemExit(f'{glb.name}: no tfrag vertices')
    xs.sort(); ys.sort(); zs.sort()
    q = lambda s, f: s[int(f * (len(s) - 1))]
    return q(xs, .002), q(zs, .002), q(xs, .998), q(zs, .998), q(ys, .5)


# The runtime's bundle limit (level_models.c MAX_MODELS)
MAX_MODELS = 80
# A model's lower LODs are bundled when its first has at least this many
# triangles: the original draws them past its LOD distances, and the runtime
# picks one by the name the game chose (level_models.c find_model)
LOD_MIN_TRIANGLES = 400


def glb_triangles(path):
    from convert_scene import read_glb
    doc, _ = read_glb(path)
    return sum(doc['accessors'][p['indices']]['count'] for m in doc.get('meshes', []) for p in m['primitives']) // 3


def bundle_models(export, levels):
    """Jak and Daxter, the level's merc models, the common pickups, then the
    lower LODs of its heavy models while the bundle has room (AI-assisted)."""
    common = export / 'levels/common'
    models = [*(common / f'{c}-lod0.glb' for c in PLAYER), *sorted(levels.glob('*-lod0.glb')),
              *sorted(levels.glob('*-geo.glb')), *(common / f'{c}-lod0.glb' for c in COMMON)]
    lower = []
    for lod0 in sorted(levels.glob('*-lod0.glb'), key=glb_triangles, reverse=True):
        if glb_triangles(lod0) < LOD_MIN_TRIANGLES:
            break
        lower += [p for p in (lod0.with_name(lod0.name[:-9] + f'-lod{k}.glb') for k in (1, 2)) if p.exists()]
    return models + lower[:max(0, MAX_MODELS - len(models))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('level', help='nickname, e.g. BEA')
    ap.add_argument('--iso', type=Path, required=True, help='the extracted disc: has DGO/ and VIS/')
    ap.add_argument('--export', type=Path, required=True, help='decompiler_out/jak1')
    ap.add_argument('--frontend', type=Path, help='goalc-dreamcast-ir.exe for build_level_code.py')
    ap.add_argument('--half', type=float, default=9.0, help="terrain window half width (m)")
    ap.add_argument('--models-python', default=sys.executable, help='a Python with numpy and Pillow')
    ap.add_argument('--skip-code', action='store_true')
    ap.add_argument('--models-only', action='store_true', help="only rebuild the level's MODELS.DSK into its staged folder")
    ap.add_argument('--vq', type=int, default=0, help='128: square opaque/masked base maps whose source reaches 128 pixels as VQ (make_level_render_assets.py --vq)')
    a = ap.parse_args()
    nick = a.level.upper()
    name, folder_name, villagep = LEVELS[nick]
    stem = name[:8].upper()
    disc = PORT / 'build/level-disc'
    work = PORT / 'build' / f'{name}-render'
    work.mkdir(parents=True, exist_ok=True)
    dgo = a.iso / 'DGO' / f'{nick}.DGO'
    levels = a.export / 'levels' / folder_name
    if a.models_only:
        run(['make_skin_models.py', *bundle_models(a.export, levels), '--out', work / 'MODELS.DSK'], python=a.models_python)
        run(['make_skin_models.py', '--flatten', work / 'MODELS.DSK'], python=a.models_python)  # one-colour flat grids merged
        shutil.copy(work / 'MODELS.DSK', disc / ('GEYSER' if stem == 'TRAINING' else stem) / 'MODELS.DSK')
        return

    if not a.skip_code:
        shared = (['villagep-obs'] if villagep else []) + BORROWED.get(nick, [])
        code = ['build_level_code.py', nick] + (['--with', *shared] if shared else [])
        if a.frontend:
            code[1:1] = ['--frontend', a.frontend]
        run(code)
    run(['build_logic_bsp.py', '--art', '--strip-merc', dgo])
    print(run(['make_level_dgo.py', nick, stem, '--art-out', work / 'ART'])[-300:])  # art on demand
    # original vis-load asks the ramdisk for VIS/<NICK>.VIS (level_dgo_rpc.c)
    (disc / 'VIS').mkdir(exist_ok=True)
    shutil.copy(a.iso / 'VIS' / f'{nick}.VIS', disc / 'VIS' / f'{nick}.VIS')

    glb = levels / f'{folder_name}-background.glb'
    package = work / 'package.dci3'
    run(['tie_lods.py', '--textured', '--compact', glb, dgo, a.export.parent.parent / 'debug_out',
         '--out', package, '--json', work / 'tie3.json'])
    x0, z0, x1, z1, y = tfrag_area(glb)
    render = ['make_level_render_assets.py', glb, package, work / 'assets',
              f'--at={(x0 + x1) / 2:.1f},{y:.1f},{(z0 + z1) / 2:.1f}',
              f'--area={x0:.0f},{z0:.0f},{x1:.0f},{z1:.0f}', '--large', '--half', str(HALF.get(nick, a.half)),
              '--header', work / 'fixture.h']
    if a.vq:
        render += ['--vq', str(a.vq)]
    # 16 m sectors, else the runtime's catalog limits pick the size (level_draw.c
    # reads it from the catalog): a dense level (Spider Cave's scaffolding) has
    # sectors past 4096 faces, so smaller ones; a sprawling one (the final boss)
    # has more than 8192 sectors, so larger ones
    # (and with them, faces up to two cells wide, short of the 4096-face global cap)
    retry = {'sector face cap exceeded': ['8', '4'], 'sector cap exceeded': ['32', '64'],
             'global cap exceeded': ['32', '64']}
    cells, report = [], None
    while report is None:
        try:
            report = run([*render, *(['--cell', cells[0]] if cells else [])])
        except SystemExit as e:
            reason = next((r for r in retry if f'RenderSectorError: {r}' in str(e)), None)
            if reason is None or (cells and cells[0] == retry[reason][-1]):
                raise
            cells = retry[reason][retry[reason].index(cells[0]) + 1:] if cells and cells[0] in retry[reason] else retry[reason]
            print(f'{reason}: {cells[0]} m sectors', flush=True)
    run(['make_skin_models.py', *bundle_models(a.export, levels), '--out', work / 'MODELS.DSK'], python=a.models_python)
    run(['make_skin_models.py', '--flatten', work / 'MODELS.DSK'], python=a.models_python)  # one-colour flat grids merged

    folder = disc / ('GEYSER' if stem == 'TRAINING' else stem)
    if folder.exists():
        shutil.rmtree(folder)
    shutil.copytree(work / 'assets', folder, ignore=shutil.ignore_patterns('*.json'))
    shutil.copy(work / 'MODELS.DSK', folder / 'MODELS.DSK')
    shutil.copytree(work / 'ART', folder / 'ART')
    # 8. the seams with neighbours already staged (Geyser Rock's with Sandover is
    # not walked across: the warp gate takes Jak between them)
    seams = []
    for pair in SEAMS:
        if nick in pair and 'TRA' not in pair:
            other = pair[1] if pair[0] == nick else pair[0]
            if (disc / f'{LEVELS[other][0][:8].upper()}.DGO').exists():
                out = run(['slice_level.py', *pair, '--iso', a.iso])
                seams.append(json.loads(out)['dgo'])
    tail = json.loads(report[report.index('{'):])
    print(json.dumps(dict(level=nick, dgo=f'{stem}.DGO', folder=folder.name, area=[x0, z0, x1, z1],
                          window=tail.get('window'), records=tail.get('instance_records'),
                          disc_bytes=sum(p.stat().st_size for p in folder.rglob('*') if p.is_file()), seams=seams,
                          ai_assisted=True), indent=1))


if __name__ == '__main__':
    main()
