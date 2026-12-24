"""Bundle skinned merc models for the level ELF's model pass (AI-assisted), ISC.

Reads the decompiler's skinned GLB exports (one skinned mesh each, named after
the original merc-ctrl, e.g. eichar-lod0) and writes one DSKB bundle. The
runtime (level_models.c) skins each model with the original game's joint
matrices, bind-pose times bone transform, read from GOAL memory every frame,
so nothing here is animation: only bind-space geometry, textures and the
GLB's inverse bind matrices, which the runtime compares with the game's own
joint bind-poses to prove the joint numbering matches.

Output is PRIVATE game-derived data: write it under build/ (git-ignored).

DSKB: 'DSKB', u32 version 1, u32 count, u32 reserved; count 48-byte entries
(char name[32] NUL padded, u32 offset, u32 bytes, u32 crc32, u32 reserved);
then each model, 32-byte aligned:
  'DSK1', u32 version 1, joints, vertices, indices, batches, textures,
  texture bytes, float centre x, y, z, scale (48 bytes);
  joints x 12 floats: the inverse bind matrix in the game's row-vector layout
  (rows 0-2 of the 3x3, then the translation in meters);
  vertices x 20 bytes: s16 x, y, z (centre + q * scale, meters, bind space),
  s16 u, v (1/1024), u8 joint[3], u8 weight[2] (the third is 255 minus both),
  u8 flags (bit 0: the same position, joints and weights as the vertex
  before it, so the runtime copies that vertex's skinned position), u32 ARGB8888;
  u16 indices, three a triangle, padded to 4 bytes; bit 15 of a triangle's third
  index (CONTINUES) marks that the next triangle of its batch starts with its
  last two indices (vertices stay below 32768);
  batches x 12 bytes: u32 first index, u32 index count, u16 texture (0xffff
  none), u16 flags (bit 0 punch-through, bit 1 translucent);
  textures: u16 width, u16 height, u32 format (1 ARGB1555, 3 ARGB4444, both
  twiddled), u32 bytes, pixels; each record 4-byte aligned.
"""
import argparse
import base64
import io
import json
import struct
import zlib
from pathlib import Path

try:  # --help works without them; converting needs both
    import numpy as np
    from PIL import Image
except ImportError:
    np = Image = None

from convert_scene import read_glb, accessor, node_matrix, WIDTHS
from convert_textured import twiddle
from strip_order import strip_order

WIDTHS['MAT4'] = 16
TEXTURE_CAP = 128
MAX_VERTICES = 32768  # the final boss: one 17,020-vertex model at every distance (16-bit indices)
MAX_JOINTS = 255


def image_rgba(doc, binary, image_id):
    if image_id is None:
        return Image.new('RGBA', (8, 8), (255, 255, 255, 255))
    info = doc['images'][image_id]
    if 'bufferView' in info:
        view = doc['bufferViews'][info['bufferView']]
        start = view.get('byteOffset', 0)
        raw = binary[start:start+view['byteLength']]
    elif info.get('uri', '').startswith(('data:image/png;base64,', 'data:image/jpeg;base64,')):
        raw = base64.b64decode(info['uri'].split(',', 1)[1], validate=True)
    else:
        raise ValueError('only embedded texture images are supported')
    image = Image.open(io.BytesIO(raw))
    if max(image.size) > 4096:
        raise ValueError('source image too large')
    return image.convert('RGBA')


def texture(doc, binary, image_id, mode, cutoff):
    image = image_rgba(doc, binary, image_id)
    dims = tuple(max(8, min(TEXTURE_CAP, 1 << (v.bit_length()-1))) for v in image.size)
    image = image.resize(dims, Image.Resampling.LANCZOS)
    width, height = dims
    out = bytearray(width*height*2)
    pixels = image.load()
    for y in range(height):
        for x in range(width):
            r, g, b, a = pixels[x, y]
            if mode == 'BLEND':
                value = (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4
            else:
                opaque = mode == 'OPAQUE' or a/255 >= cutoff
                value = int(opaque) << 15 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3
            struct.pack_into('<H', out, twiddle(x, y, width, height)*2, value)
    return width, height, 3 if mode == 'BLEND' else 1, bytes(out)


def top3(joints, weights):
    order = np.argsort(-weights, kind='stable')[:3]
    j = joints[order].astype(int)
    w = weights[order].astype(float)
    total = w.sum()
    if not total > 0:
        raise ValueError('vertex without skin weight')
    w = w/total
    q0 = int(round(w[0]*255))
    q1 = int(round(w[1]*255))
    q1 = min(q1, 255-q0)
    j = [int(j[k]) if w[k] > 0 else int(j[0]) for k in range(3)]
    return j, [q0, q1]


CONTINUES = 0x8000


def mark_continuations(indices, batches):
    """Bit 15 of each triangle's third index set when the next triangle of the
    same batch starts with its last two indices (AI-assisted)."""
    out = [i & 0x7fff for i in indices]
    for first, count, *_ in batches:
        for k in range(first, first+count-3, 3):
            if out[k+3] == out[k+1] and out[k+4] == out[k+2]:
                out[k+2] |= CONTINUES
    return out


def canonical(joints, weights):
    """One spelling of a vertex's joints and weights (AI-assisted): a joint
    once, heaviest first, then by number, and an unused place names the first
    joint. The third weight is 255 less the other two."""
    total = {}
    for joint, weight in zip(joints, (*weights, 255-sum(weights))):
        if weight:
            total[joint] = total.get(joint, 0)+weight
    pairs = sorted(total.items(), key=lambda p: (-p[1], p[0]))
    names = [p[0] for p in pairs]+[pairs[0][0]]*(3-len(pairs))
    values = [p[1] for p in pairs]+[0]*(3-len(pairs))
    return names, values[:2]


def group_order(positions, sets):
    """A vertex order with equal joints and weights adjacent, and within them
    equal positions (AI-assisted): each group at its first member's place,
    members in their order. Returns the order and each vertex's mark: 1 when
    its position, joints and weights are the vertex before's, 2 when only its
    joints and weights are, 0 when it starts a set."""
    groups = {}
    for k, (position, key) in enumerate(zip(positions, sets)):
        groups.setdefault(key, {}).setdefault(position, []).append(k)
    order = [k for group in groups.values() for members in group.values() for k in members]
    marks = [0 if k == 0 or sets[order[k]] != sets[order[k-1]] else
             1 if positions[order[k]] == positions[order[k-1]] else 2 for k in range(len(order))]
    return order, marks


def group(path):
    """An existing bundle's vertices grouped by skin (group_order), in place."""
    data = bytearray(path.read_bytes())
    _, version, count, _ = struct.unpack_from('<4s3I', data, 0)
    entry = '<64s4I' if version == 2 else '<32s4I'  # version 1: 32-byte names
    for e in range(count):
        at = 16+struct.calcsize(entry)*e
        name, offset, size, _, reserved = struct.unpack_from(entry, data, at)
        _, _, joints, verts, nidx, nbatch = struct.unpack_from('<4s5I', data, offset)
        vb = offset+48+48*joints
        records = [bytearray(data[vb+20*k:vb+20*k+20]) for k in range(verts)]
        for r in records:
            j, w = canonical(r[10:13], r[13:15])
            r[10:15] = bytes((*j, *w))
        order, marks = group_order([bytes(r[0:6]) for r in records], [bytes(r[10:15]) for r in records])
        where = {old: new for new, old in enumerate(order)}
        for new, old in enumerate(order):
            r = records[old]
            r[15] = marks[new]
            data[vb+20*new:vb+20*new+20] = r
        ix = vb+20*verts
        flat = [where[i & 0x7fff] for i in struct.unpack_from(f'<{nidx}H', data, ix)]
        b = ix+2*nidx+(-(2*nidx)) % 4
        batches = [struct.unpack_from('<IIHH', data, b+12*k) for k in range(nbatch)]
        struct.pack_into(f'<{nidx}H', data, ix, *mark_continuations(flat, batches))
        struct.pack_into(entry, data, at, name, offset, size, zlib.crc32(bytes(data[offset:offset+size])), reserved)
    path.write_bytes(bytes(data))


def restrip(path):
    """An existing bundle's index lists put in strip order, in place."""
    data = bytearray(path.read_bytes())
    _, version, count, _ = struct.unpack_from('<4s3I', data, 0)
    entry = '<64s4I' if version == 2 else '<32s4I'  # version 1: 32-byte names
    for e in range(count):
        at = 16+struct.calcsize(entry)*e
        name, offset, size, _, reserved = struct.unpack_from(entry, data, at)
        _, _, joints, verts, nidx, nbatch = struct.unpack_from('<4s5I', data, offset)
        ix = offset+48+48*joints+20*verts
        flat = [i & 0x7fff for i in struct.unpack_from(f'<{nidx}H', data, ix)]
        b = ix+2*nidx+(-(2*nidx)) % 4
        for k in range(nbatch):
            first, n, _, _ = struct.unpack_from('<IIHH', data, b+12*k)
            flat[first:first+n] = strip_order(flat[first:first+n])
        batches = [struct.unpack_from('<IIHH', data, b+12*k) for k in range(nbatch)]
        struct.pack_into(f'<{nidx}H', data, ix, *mark_continuations(flat, batches))
        struct.pack_into(entry, data, at, name, offset, size, zlib.crc32(bytes(data[offset:offset+size])), reserved)
    path.write_bytes(bytes(data))


def flatten_blob(blob):
    """A flat grid model drawn in one colour, as fewer triangles (AI-assisted).

    A model qualifies when it has one batch, every vertex has the same colour,
    joints and weights and the same height (quantized y), and its texture (if
    any) is one colour, so texture coordinates cannot show: Spider Cave's main
    pool, a 1946-triangle grid textured solid black. Its full grid cells are
    merged into rectangles (two triangles each); cells only half covered keep
    their triangle. Winding is free: level_models.c draws with culling off.
    Returns the new blob, or None when the model does not
    qualify or is not a grid of axis-aligned cells.
    """
    _, version, joints, verts, nidx, nbatch, ntex, tbytes = struct.unpack_from('<4s7I', blob, 0)
    head = blob[:48]
    if nbatch != 1 or ntex > 1:
        return None
    vb = 48+48*joints
    recs = [struct.unpack_from('<5h3B2BBI', blob, vb+20*k) for k in range(verts)]
    if len({r[1] for r in recs}) != 1 or len({r[5:10] for r in recs}) != 1 or len({r[11] for r in recs}) != 1:
        return None
    ix = vb+20*verts
    flat = [i & 0x7fff for i in struct.unpack_from(f'<{nidx}H', blob, ix)]
    b = ix+2*nidx+(-(2*nidx)) % 4
    first, count, slot, bflags = struct.unpack_from('<IIHH', blob, b)
    tex = blob[b+12:]
    if ntex:
        w, h, fmt, nb = struct.unpack_from('<HHII', tex, 0)
        pixels = tex[12:12+nb]
        if len(set(struct.unpack_from(f'<{nb//2}H', pixels, 0))) != 1:
            return None
    if first != 0 or count != nidx:
        return None
    xs = sorted({r[0] for r in recs})
    zs = sorted({r[2] for r in recs})
    xi = {v: k for k, v in enumerate(xs)}
    zi = {v: k for k, v in enumerate(zs)}
    cells = {}
    sign = None
    for t in range(0, nidx, 3):
        p = [(recs[flat[t+k]][0], recs[flat[t+k]][2]) for k in range(3)]
        cross = (p[1][0]-p[0][0])*(p[2][1]-p[0][1])-(p[1][1]-p[0][1])*(p[2][0]-p[0][0])
        if cross == 0:
            return None
        if sign is None:
            sign = cross > 0  # the runtime draws models without culling: any winding
        i0, i1 = xi[min(q[0] for q in p)], xi[max(q[0] for q in p)]
        j0, j1 = zi[min(q[1] for q in p)], zi[max(q[1] for q in p)]
        if i1 != i0+1 or j1 != j0+1:
            return None
        cells.setdefault((i0, j0), []).append(p)
    full = set()
    partial = []
    for c, tris in cells.items():
        corners = {q for p in tris for q in p}
        if len(tris) == 2 and len(corners) == 4:
            full.add(c)
        elif len(tris) == 1:
            partial.append(tris[0])
        else:
            return None
    used = set()
    rects = []
    for j in range(len(zs)-1):
        for i in range(len(xs)-1):
            if (i, j) not in full or (i, j) in used:
                continue
            i1 = i
            while (i1+1, j) in full and (i1+1, j) not in used:
                i1 += 1
            j1 = j
            while all((k, j1+1) in full and (k, j1+1) not in used for k in range(i, i1+1)):
                j1 += 1
            for jj in range(j, j1+1):
                for k in range(i, i1+1):
                    used.add((k, jj))
            rects.append((xs[i], zs[j], xs[i1+1], zs[j1+1]))
    y = recs[0][1]
    keep = recs[0]
    vertices = {}
    indices = []

    def vert(x, z):
        if (x, z) not in vertices:
            vertices[(x, z)] = len(vertices)
        return vertices[(x, z)]

    def tri(p):
        cross = (p[1][0]-p[0][0])*(p[2][1]-p[0][1])-(p[1][1]-p[0][1])*(p[2][0]-p[0][0])
        if (cross > 0) != sign:
            p = [p[0], p[2], p[1]]
        indices.extend(vert(*q) for q in p)
    for x0, z0, x1, z1 in rects:
        tri([(x0, z0), (x1, z0), (x1, z1)])
        tri([(x0, z0), (x1, z1), (x0, z1)])
    for p in partial:
        tri(p)
    indices = strip_order(indices)
    if len(indices) >= nidx:
        return None
    out = bytearray(head)
    struct.pack_into('<II', out, 12, len(vertices), len(indices))
    out += blob[48:vb]
    for (x, z) in vertices:
        out += struct.pack('<5h3B2BBI', x, y, z, 0, 0, *keep[5:10], 0, keep[11])
    out += struct.pack(f'<{len(indices)}H', *mark_continuations(indices, [(0, len(indices))]))
    if len(out) % 4:
        out += b'\0'*(4-len(out) % 4)
    out += struct.pack('<IIHH', 0, len(indices), slot, bflags)
    out += tex
    return bytes(out)


def append(path, glbs, limit):
    """An existing bundle with more models added (AI-assisted): a model it
    already has is replaced. Past LIMIT models, its last lower LODs (-lod1,
    -lod2: optional, the runtime keeps the LOD it has) are dropped to make room."""
    data = path.read_bytes()
    _, version, count, _ = struct.unpack_from('<4s3I', data, 0)
    if version != 2:
        raise SystemExit(f'{path}: version {version}, append needs 2')
    blobs = []
    for e in range(count):
        name, offset, size, _, reserved = struct.unpack_from('<64s4I', data, 16+80*e)
        blobs.append([name.rstrip(bytes(1)).decode(), data[offset:offset+size], reserved])
    for glb in glbs:
        blob, _ = model(glb)
        old = [b for b in blobs if b[0] == glb.stem]
        if old:
            old[0][1] = blob
        else:
            blobs.append([glb.stem, blob, 0])
    added = {g.stem for g in glbs}
    while len(blobs) > limit:
        lower = [i for i, b in enumerate(blobs) if b[0][-5:] in ('-lod1', '-lod2') and b[0] not in added]
        if not lower:
            raise SystemExit(f'{path}: {len(blobs)} models, no lower LOD left to drop for the limit {limit}')
        print(f'{path}: dropped {blobs[lower[-1]][0]}')
        del blobs[lower[-1]]
    header = bytearray(struct.pack('<4s3I', b'DSKB', 2, len(blobs), 0))
    offset = (len(header)+80*len(blobs)+31) & ~31
    entries = bytearray()
    body = bytearray()
    for name, blob, reserved in blobs:
        entries += struct.pack('<64s4I', name.encode(), offset+len(body), len(blob), zlib.crc32(blob), reserved)
        body += blob
        body += bytes((-len(body)) % 32)
    out = header+entries
    out += bytes(offset-len(out))
    path.write_bytes(bytes(out+body))


def flatten(path):
    """An existing bundle with its flat one-colour grid models merged (flatten_blob), rewritten."""
    data = path.read_bytes()
    _, version, count, _ = struct.unpack_from('<4s3I', data, 0)
    entry = '<64s4I' if version == 2 else '<32s4I'
    size_e = struct.calcsize(entry)
    blobs = []
    for e in range(count):
        name, offset, size, _, reserved = struct.unpack_from(entry, data, 16+size_e*e)
        blob = data[offset:offset+size]
        new = flatten_blob(blob)
        if new is not None:
            print(f"{name.rstrip(bytes(1)).decode()}: {struct.unpack_from('<I', blob, 16)[0]//3} -> {struct.unpack_from('<I', new, 16)[0]//3} triangles")
            blob = new
        blobs.append((name, blob, reserved))
    header = bytearray(struct.pack('<4s3I', b'DSKB', version, count, 0))
    offset = (len(header)+size_e*count+31) & ~31
    entries = bytearray()
    body = bytearray()
    for name, blob, reserved in blobs:
        entries += struct.pack(entry, name, offset+len(body), len(blob), zlib.crc32(blob), reserved)
        body += blob
        body += bytes((-len(body)) % 32)
    out = header+entries
    out += bytes(offset-len(out))
    path.write_bytes(bytes(out+body))


def model(path):
    doc, binary = read_glb(path)

    def acc(i):
        return np.array(accessor(doc, binary, i))
    nodes = doc['nodes']
    meshes = [n for n in nodes if 'mesh' in n]
    # A lower LOD (fisher-lod1) is exported as one mesh without a skin, its
    # vertices in the same bind space with the same joint numbers as its
    # first LOD's (AI-assisted): it takes that LOD's skin.
    lod0 = path.with_name(path.name[:-len('-lod1.glb')]+'-lod0.glb') if path.name[-9:-5] == '-lod' and path.name[-5] in '12' else None
    if len(meshes) == 1 and 'skin' not in meshes[0] and lod0 is not None and lod0.exists():
        skin_doc, skin_binary = read_glb(lod0)
        skin_nodes = [n for n in skin_doc['nodes'] if 'mesh' in n and 'skin' in n]
        if len(skin_nodes) != 1:
            raise ValueError(f'{path.name}: {lod0.name} has no single skinned mesh')
        skin = skin_doc['skins'][skin_nodes[0]['skin']]
        ibm_raw = np.array(accessor(skin_doc, skin_binary, skin['inverseBindMatrices']))
    elif len(meshes) != 1 or 'skin' not in meshes[0]:
        raise ValueError(f'{path.name}: exactly one skinned mesh node required')
    else:
        skin = doc['skins'][meshes[0]['skin']]
        ibm_raw = acc(skin['inverseBindMatrices'])
    node = meshes[0]
    if np.max(np.abs(np.array(node_matrix(node)).reshape(4, 4).T-np.eye(4))) > 1e-7:
        raise ValueError(f'{path.name}: transformed mesh node unsupported')
    joint_count = len(skin['joints'])
    if not 3 <= joint_count <= MAX_JOINTS:
        raise ValueError(f'{path.name}: joint count {joint_count}')
    ibm = ibm_raw.reshape(-1, 4, 4).transpose(0, 2, 1)  # column-vector M
    if len(ibm) != joint_count or not np.isfinite(ibm).all():
        raise ValueError(f'{path.name}: inverse bind matrices')
    rows = np.concatenate([ibm[:, :3, 0], ibm[:, :3, 1], ibm[:, :3, 2], ibm[:, :3, 3]], axis=1)

    vertices = []
    keys = {}
    indices = []
    batches = []
    textures = []
    texture_slots = {}
    for primitive in doc['meshes'][node['mesh']]['primitives']:
        if primitive.get('mode', 4) != 4:
            raise ValueError(f'{path.name}: triangle primitives required')
        attrs = primitive['attributes']
        pos = acc(attrs['POSITION'])
        uv = acc(attrs['TEXCOORD_0']) if 'TEXCOORD_0' in attrs else np.zeros((len(pos), 2))
        colour = acc(attrs['COLOR_0']) if 'COLOR_0' in attrs else np.ones((len(pos), 4))
        if colour.shape[1] == 3:
            colour = np.column_stack((colour, np.ones(len(pos))))
        joints = acc(attrs['JOINTS_0']).astype(int)
        weights = acc(attrs['WEIGHTS_0'])
        raw = acc(primitive['indices']).astype(int).ravel()
        if len(raw) % 3 or raw.max() >= len(pos) or raw.min() < 0:
            raise ValueError(f'{path.name}: bad indices')
        joints = np.where(weights > 0, joints, 0)  # unweighted slots may name any joint
        if joints[raw].max() >= joint_count or joints[raw].min() < 0:
            raise ValueError(f'{path.name}: joint index outside the skin')
        material = doc['materials'][primitive['material']] if 'material' in primitive else {}
        pbr = material.get('pbrMetallicRoughness', {})
        factor = np.array(pbr.get('baseColorFactor', [1, 1, 1, 1]), dtype=float)
        mode = material.get('alphaMode', 'OPAQUE')
        cutoff = material.get('alphaCutoff', 0.5)
        tex = pbr.get('baseColorTexture')
        image = doc['textures'][tex['index']]['source'] if tex else None
        slot = 0xffff
        if image is not None:
            key = (image, mode, cutoff)
            if key not in texture_slots:
                texture_slots[key] = len(textures)
                textures.append(texture(doc, binary, image, mode, cutoff))
            slot = texture_slots[key]
        flags = 1 if mode == 'MASK' else 2 if mode == 'BLEND' else 0
        first = len(indices)
        for original in raw:
            j, w = canonical(*top3(joints[original], weights[original]))
            c = np.clip(np.rint(colour[original]*factor*255), 0, 255).astype(int)
            argb = int(c[3]) << 24 | int(c[0]) << 16 | int(c[1]) << 8 | int(c[2])
            p = tuple(float(v) for v in pos[original])
            t = (float(uv[original][0]), float(uv[original][1]))
            key = (p, t, argb, tuple(j), tuple(w))
            if key not in keys:
                keys[key] = len(vertices)
                vertices.append(key)
            indices.append(keys[key])
        indices[first:] = strip_order(indices[first:])
        batches.append((first, len(raw), slot, flags))
    if not 0 < len(vertices) <= MAX_VERTICES:
        raise ValueError(f'{path.name}: vertex budget {len(vertices)}')
    order, marks = group_order([v[0] for v in vertices], [(v[3], v[4]) for v in vertices])
    where = {old: new for new, old in enumerate(order)}
    vertices = [vertices[k] for k in order]
    indices = [where[i] for i in indices]

    p = np.array([v[0] for v in vertices])
    lo, hi = p.min(axis=0), p.max(axis=0)
    centre = (lo+hi)/2
    scale = float(max(np.max(hi-lo)/2, 1e-6)/32767)
    q = np.rint((p-centre)/scale).astype(int)
    if np.max(np.abs(q)) > 32767:
        raise ValueError(f'{path.name}: position quantization')
    uvq = np.rint(np.array([v[1] for v in vertices])*1024).astype(int)
    if np.max(np.abs(uvq)) > 32767:
        raise ValueError(f'{path.name}: UV outside +-32')

    out = bytearray(struct.pack('<4s7I4f', b'DSK1', 1, joint_count, len(vertices), len(indices),
                                len(batches), len(textures), sum(len(t[3]) for t in textures),
                                *centre, scale))
    out += rows.astype('<f4').tobytes()
    for k, (_, _, argb, j, w) in enumerate(vertices):
        # a follower's quantized position equals its leader's: the same float position
        out += struct.pack('<5h3B2BBI', *q[k], *uvq[k], *j, *w, marks[k], argb)
    out += struct.pack(f'<{len(indices)}H', *mark_continuations(indices, batches))
    if len(out) % 4:
        out += b'\0'*(4-len(out) % 4)
    for batch in batches:
        out += struct.pack('<IIHH', *batch)
    for width, height, fmt, pixels in textures:
        out += struct.pack('<HHII', width, height, fmt, len(pixels))+pixels
        if len(out) % 4:
            out += b'\0'*(4-len(out) % 4)
    position_error = float(np.max(np.abs(centre+q*scale-p)))
    report = dict(joints=joint_count, vertices=len(vertices), triangles=len(indices)//3, batches=len(batches),
                  textures=len(textures), texture_bytes=sum(len(t[3]) for t in textures), bytes=len(out),
                  position_error_m=position_error,
                  modes={m: sum(1 for b in batches if b[3] == f) for m, f in (('opaque', 0), ('punch', 1), ('translucent', 2))})
    return bytes(out), report


def bundle(paths):
    blobs = []
    report = {}
    for path in paths:
        name = path.stem
        if len(name.encode()) >= 64:
            raise ValueError(f'{name}: name longer than 63 bytes')
        blob, info = model(path)
        blobs.append((name, blob))
        report[name] = info
    # version 2: 64-byte names (water-anim-village1-rice-paddy-mid-lod0); version 1 had 32
    header = bytearray(struct.pack('<4s3I', b'DSKB', 2, len(blobs), 0))
    offset = len(header)+80*len(blobs)
    offset = (offset+31) & ~31
    entries = bytearray()
    body = bytearray()
    for name, blob in blobs:
        entries += struct.pack('<64s4I', name.encode(), offset+len(body), len(blob), zlib.crc32(blob), 0)
        body += blob
        body += b'\0'*((-len(body)) % 32)
    data = header+entries
    data += b'\0'*(offset-len(data))
    return bytes(data+body), report


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('glb', type=Path, nargs='*')
    parser.add_argument('--out', type=Path, help='DSKB bundle to write (under build/)')
    parser.add_argument('--restrip', type=Path, nargs='+', help='put existing bundles in strip order, in place')
    parser.add_argument('--group', type=Path, nargs='+', help="group existing bundles' vertices by skin, in place")
    parser.add_argument('--flatten', type=Path, nargs='+', help='merge flat one-colour grid models of existing bundles, in place')
    parser.add_argument('--append', type=Path, help='add the GLB models to this existing bundle, in place')
    parser.add_argument('--limit', type=int, default=80, help="the runtime's model cap (level_models.c MAX_MODELS)")
    args = parser.parse_args()
    if args.append:
        append(args.append, args.glb, args.limit)
        return
    if args.flatten:
        for path in args.flatten:
            flatten(path)
        return
    if args.group:
        for path in args.group:
            group(path)
        return
    if args.restrip:
        for path in args.restrip:
            restrip(path)
        return
    if not args.glb or not args.out:
        parser.error('GLB files and --out are required')
    if np is None or Image is None:
        parser.error('numpy and Pillow are required')
    data, report = bundle(args.glb)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(data)
    summary = dict(ai_assisted=True, bytes=len(data), models=report)
    args.out.with_suffix('.json').write_text(json.dumps(summary, indent=2)+'\n')
    print(json.dumps(dict(bytes=len(data), models={k: (v['vertices'], v['triangles'], v['bytes']) for k, v in report.items()})))


if __name__ == '__main__':
    main()
