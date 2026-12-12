"""Build the PC port's jak1 mips2c functions natively for SH-4 (AI-assisted), ISC.

The C++ translations in game/mips2c/jak1_functions compile for SH-4 unchanged,
against mips2c_dc.cpp's services and mips2c_dc/immintrin.h (a scalar stand-in for
the SSE intrinsics vu.h uses). This script:

- finds every gLinkedFunctionTable.reg(...) in the selected files, with the
  namespace whose execute/link() it belongs to;
- gives each registered name its GOAL signature: a (def-mips2c NAME TYPE) in
  goal_src, a method's entry in all-types.gc (by its ";; N" id), or a
  define-extern there. Helpers typed only `function` are called by other mips2c
  code through jalr with integer registers, so all eight arguments are u64;
- fails if an entry would take fewer arguments than its execute() reads before
  writing them (CALLED_AS gives such functions the type they are called with);
- writes build/mips2c/mips2c_dc_table.inc: one C wrapper per name with that
  native signature (float where GOAL has float, u64 otherwise), the link()
  list, and the name -> wrapper table;
- compiles the files and mips2c_dc.cpp with sh-elf-g++ into
  build/mips2c/libdcmips2c.a;
- builds the host oracle (host_mips2c_oracle.cpp with the unchanged files and real
  SSE, as desktop runs them) and writes its results for mips2c_cases.h to
  build/mips2c/mips2c_cases_expect.h, which the Flycast boot compares against.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

DEFAULT_FILES = ('collide_cache', 'sky_tng', 'collide_edge_grab', 'collide_mesh', 'generic_effect',
                 'generic_merc', 'ripple', 'bones', 'generic_effect2', 'collide_func', 'collide_probe', 'generic_tie',
                 'joint', 'merc_blend_shape', 'ocean', 'ocean_vu0', 'shadow', 'sparticle', 'sparticle_launcher', 'tfrag',
                 'tie_methods', 'draw_string', 'texture', 'time_of_day')
# Built at -O2 over the -Os default: they carry most of the level frame's mips2c
# time, and -O2 inlines the ExecutionContext accessors for about 41 KiB more code.
HOT_FILES = ('collide_cache', 'sky_tng', 'ocean', 'ocean_vu0', 'sparticle', 'bones', 'collide_func', 'collide_probe')
# Not joint: at -O2 it grows by 36 KiB, and with it the Jak ELF's GAME.CGO load runs out of arena.
# -O2 alone. Raising GCC's inlining limits for these files (large-function-growth and the
# rest) adds 41 KiB more, and with that the level ELF's code startups run out of memory.
# -fno-tree-loop-distribute-patterns: at -O2 GCC turns the accessors' lane loops
# (vmove and the rest, four floats) into memcpy calls, about 7% of the camera's time.
HOT_FLAGS = ['-O2', '-fno-tree-loop-distribute-patterns']
# The files whose functions the level ELF's frames call (a call count of every
# function over a level run, 2026-11-11). The other 13 build data for PS2
# renderers the level turns off (sky, generic, merc, shadow, tfrag, tie, the
# ocean's renderer, text, textures); GAME.CGO's lookups of their functions get
# the stub that fails explicitly if one is ever called. About 420 KiB of code.
LEVEL_FILES = ('collide_cache', 'collide_edge_grab', 'collide_mesh', 'ripple', 'collide_func', 'collide_probe',
               'joint', 'ocean_vu0', 'sparticle', 'sparticle_launcher', 'time_of_day', 'draw_string')
# Text for the HUD and menus (level_hud.c reads what it writes): called a few
# dozen times a frame, so it stays at -Os, 13.5 KiB, not the level's -O2.
LEVEL_SMALL_FILES = ('draw_string',)
# The level's library is a third of the full one, so all of it builds at -O2 with
# GCC's inlining limits raised: the accessors of ExecutionContext inline into the
# translated functions instead of being called once per MIPS instruction.
LEVEL_FLAGS = ['-O2', '-fno-tree-loop-distribute-patterns', '--param', 'large-function-growth=2000', '--param', 'large-function-insns=100000',
               '--param', 'inline-unit-growth=1000', '--param', 'max-inline-insns-single=400',
               '--param', 'large-stack-frame-growth=5000']
CPP_TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)


def cpp_code(text):
    return CPP_TOKEN.sub(lambda m: m[0] if m[0].startswith('"') else ' ', text)


def registrations(path):
    """(namespace, name) for each reg() call, in file order."""
    code = cpp_code(path.read_text(encoding='utf-8'))
    events = [(m.start(), 'ns', m[1]) for m in re.finditer(r'\bnamespace\s+(\w+)\s*\{', code)]
    events += [(m.start(), 'reg', m[1]) for m in
               re.finditer(r'\bgLinkedFunctionTable\s*\.\s*reg\s*\(\s*"((?:\\.|[^"\\])*)"', code)]
    current, out = None, []
    for _, kind, value in sorted(events):
        if kind == 'ns':
            current = value
        else:
            if not current:
                raise ValueError(f'{path.name}: registration {value} outside a function namespace')
            out.append((current, value))
    return out


def split_type(text):
    """Top-level items of a parenthesized GOAL type list."""
    text = text.strip()
    if not text.startswith('('):
        return text
    items, depth, token = [], 0, ''
    for ch in text[1:-1]:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch.isspace() and depth == 0:
            if token:
                items.append(token)
            token = ''
        else:
            token += ch
    if token:
        items.append(token)
    return items


def balanced(text, start):
    depth = 0
    for i in range(start, len(text)):
        depth += {'(': 1, ')': -1}.get(text[i], 0)
        if depth == 0:
            return text[start:i + 1]
    raise ValueError('unbalanced type')


# Functions whose declared type leaves out arguments the code reads.
# fill-from-background calls methods 27 and 28 as its import-mesh-func,
# (function collide-cache object none), with the mesh in a1.
# collide-do-primitives is declared (function float), but
# moving-sphere-triangle-intersect jumps to it with its own a0-t0 (sphere, move,
# radius, tri, out point) still in place.
CALLED_AS = {
    '(method 27 collide-cache)': (['u64', 'u64'], 'u64'),
    '(method 28 collide-cache)': (['u64', 'u64'], 'u64'),
    'collide-do-primitives': (['u64'] * 5, 'float'),
}


ARG_REGS = ('a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3')
STORE_OPS = {'sb', 'sh', 'sw', 'sd', 'sq', 'swc1', 'sqc2'}
# Entered only by a direct C call from another translated function (render-ocean-quad
# returns draw_large_polygon_ocean::execute(c)), so what it reads from the caller's
# registers never passes through its entry.
DIRECT_ONLY = {'draw-large-polygon-ocean'}


def argument_reads(body):
    """Argument registers an execute() body reads before writing them, in textual
    order. It ignores control flow, so it can only over-report a read."""
    written, read = set(), set()
    for line in body.splitlines():
        code = line.split('//')[0]
        for m in re.finditer(r'get_fake_spad_addr2?\((\w+),|gprs\[(\w+)\]\.\w+(?:\[\d+\])? =', code):
            written.add(m[1] or m[2])
        for m in re.finditer(r'\b(?:sgpr64|gpr_src)\((\w+)\)', code):
            if m[1] in ARG_REGS and m[1] not in written:
                read.add(m[1])
        for m in re.finditer(r'c->(\w+)\(([^;]*)\);', code):
            operands = [x.strip() for x in m[2].split(',')]
            sources = operands if m[1] in STORE_OPS else operands[1:]
            read.update(r for r in sources if r in ARG_REGS and r not in written)
            if m[1] not in STORE_OPS and operands[0] in ARG_REGS:
                written.add(operands[0])
    return read


def execute_bodies(path):
    """namespace -> its execute() body, for the namespaces that define one."""
    code = cpp_code(path.read_text(encoding='utf-8'))
    out = {}
    for m in re.finditer(r'\bnamespace\s+(\w+)\s*\{', code):
        start = code.find('u64 execute(void* ctxt) {', m.end())
        if start < 0:
            continue
        nxt = re.compile(r'\bnamespace\s+\w+\s*\{').search(code, m.end())
        if nxt and nxt.start() < start:
            continue
        end = code.find('void link()', start)
        out[m[1]] = code[start:end if end > 0 else len(code)]
    return out


def check_arguments(path, entries):
    """Raise if a generated entry takes fewer arguments than its code reads."""
    bodies = execute_bodies(path)
    for namespace, name, (args, _) in entries:
        if name in DIRECT_ONLY or namespace not in bodies:
            continue
        reads = argument_reads(bodies[namespace])
        need = max((ARG_REGS.index(r) + 1 for r in reads), default=0)
        if need > len(args):
            raise ValueError(f'{name}: reads {",".join(sorted(reads, key=ARG_REGS.index))} '
                             f'but its entry takes {len(args)}; give it CALLED_AS or DIRECT_ONLY')


def signature(name, goal_text, all_types):
    """(argument kinds, result kind); kinds are 'float' or 'u64'."""
    if name in CALLED_AS:
        return CALLED_AS[name]
    def kinds(types):
        out = []
        for t in types:
            if t in ('uint128', 'int128', 'vector4w', 'vf'):
                raise ValueError(f'{name}: 128-bit argument {t} unsupported')
            out.append('float' if t == 'float' else 'u64')
        return out
    m = re.search(r'\(def-mips2c\s+' + re.escape(name) + r'\s+', goal_text)
    if m:
        type_text = balanced(goal_text, m.end()) if goal_text[m.end()] == '(' else goal_text[m.end():].split(')')[0]
    else:
        method = re.fullmatch(r'\(method (\d+) ([^\s()]+)\)', name)
        type_text = None
        if method:
            index, owner = method.groups()
            line, seen = None, owner
            while seen and not line:  # an inherited method is declared on an ancestor
                block = re.search(r'\(deftype ' + re.escape(seen) + r' \((\S+)\).*?(?=\n\(deftype |\Z)', all_types, re.S)
                if not block:
                    break
                line = re.search(r'^\s*\((\S+) (\(.*\)) (\S+)\)\s*;; ' + index + r'\b', block[0], re.M)
                seen = block[1] if block[1] != seen else None
            if not line:
                raise ValueError(f'{name}: no method {index} in deftype {owner} or its parents')
            return kinds(split_type(line[2])), ('float' if line[3] == 'float' else 'u64')
        m = re.search(r'\(define-extern ' + re.escape(name) + r' ', all_types)
        if m:
            type_text = balanced(all_types, m.end()) if all_types[m.end()] == '(' else all_types[m.end():].split(')')[0]
    if not type_text or type_text.strip() == 'function':
        return ['u64'] * 8, 'u64'  # internal helper: called through jalr with GPRs
    items = split_type(type_text)
    if not isinstance(items, list) or items[0] != 'function':
        raise ValueError(f'{name}: not a function type: {type_text}')
    return kinds(items[1:-1]), ('float' if items[-1] == 'float' else 'u64')


def callees(path):
    """GOAL functions translated code calls through jalr: the symbol loaded into t9
    (a cache field, bound by name in link()) before each c->jalr(call_addr)."""
    text = path.read_text(encoding='utf-8', errors='replace')
    names = dict(re.findall(r'cache\.([a-z_0-9]+) = intern_from_c\("([^"]+)"\)', text))
    called, loaded = [], None
    for line in text.splitlines():
        m = re.search(r'load_symbol2?\(t9, cache\.([a-z_0-9]+)\)', line)
        if m:
            loaded = m[1]
        if re.match(r'\s*c->jalr\(call_addr\)', line) and loaded in names:
            called.append(names[loaded])
    return list(dict.fromkeys(called))


def table(entries, typed_callees=(), pp_names=frozenset()):
    lines = ['/* Generated by build_mips2c.py (AI-assisted). */', 'namespace Mips2C::jak1 {']
    for namespace in dict.fromkeys(ns for ns, _, _ in entries):
        lines.append(f'namespace {namespace} {{ u64 execute(void*); void link(); }}')
    lines.append('}')
    lines.append('static void (*const dc_links[])() = {')
    lines += [f'  &Mips2C::jak1::{ns}::link,' for ns in dict.fromkeys(ns for ns, _, _ in entries)]
    lines.append('};')
    lines.append('namespace {')
    for i, (_, name, (args, result)) in enumerate(entries):
        if len(args) > 8:
            raise ValueError(f'{name}: more than eight arguments')
        params = ', '.join(f'{"float" if k == "float" else "u64"} a{j}' for j, k in enumerate(args)) or 'void'
        values = [f'to_bits(a{j})' if k == 'float' else f'a{j}' for j, k in enumerate(args)]
        values += ['0'] * (8 - len(values))
        call = f'dc_run({i}, args)'
        ret = f'return from_bits({call});' if result == 'float' else f'return {call};'
        rtype = 'float' if result == 'float' else 'u64'
        lines.append(f'/* {name} */')
        lines.append(f'{rtype} dc_w{i}({params}) {{ const u64 args[8] = {{{", ".join(values)}}}; {ret} }}')
        # A generic entry for the differential cases: eight u64 (float arguments as
        # bits) through the typed wrapper, so the cases exercise the native ABI.
        actuals = ', '.join(f'from_bits(a[{j}])' if k == 'float' else f'a[{j}]' for j, k in enumerate(args))
        call_typed = f'dc_w{i}({actuals})'
        lines.append(f'u64 dc_g{i}(const u64* a) {{ return {"to_bits(" + call_typed + ")" if result == "float" else call_typed}; }}')
    # pp: the translation names s6, which dc_run fills with the current process
    # (AI-assisted); for the rest that lookup is skipped.
    lines.append('struct DcEntry { const char* name; uint32_t entry; u64 (*generic)(const u64*); bool pp; };')
    lines.append('const DcEntry dc_entries[] = {')
    for i, (_, name, _) in enumerate(entries):
        lines.append(f'  {{"{name}", (uint32_t)(uintptr_t)&dc_w{i}, &dc_g{i}, {"true" if name in pp_names else "false"}}},')
    lines.append('};')
    # Native GOAL functions with a float argument or result that translated code
    # calls through jalr. Desktop GOAL takes every argument in a GPR, so jalr passes
    # eight u64. SH-4 GOAL uses the C convention: float arguments in FPU registers,
    # later integers on the stack counting only the integers. Each is called here
    # with its own prototype, float arguments from the low 32 bits of their GPR and
    # a float result back as its bits in v0.
    for i, (name, (args, result)) in enumerate(typed_callees):
        if len(args) > 8:
            raise ValueError(f'{name}: more than eight arguments')
        params = ', '.join('float' if k == 'float' else 'u64' for k in args) or 'void'
        actuals = ', '.join(f'from_bits(a[{j}])' if k == 'float' else f'a[{j}]' for j, k in enumerate(args))
        rtype = 'float' if result == 'float' else 'u64'
        call = f'reinterpret_cast<{rtype} (*)({params})>((uintptr_t)addr)({actuals})'
        lines.append(f'/* {name} */')
        lines.append(f'u64 dc_c{i}(u32 addr, const u64* a) {{ return {"(u64)to_bits(" + call + ")" if result == "float" else call}; }}')
    lines.append('struct DcCallee { const char* name; u64 (*call)(u32, const u64*); };')
    lines.append('const DcCallee dc_callees[] = {')
    for i, (name, _) in enumerate(typed_callees):
        lines.append(f'  {{"{name}", &dc_c{i}}},')
    lines.append('  {nullptr, nullptr},')
    lines.append('};')
    lines.append('}  // namespace')
    return '\n'.join(lines) + '\n'


def main():
    port = Path(__file__).resolve().parent
    root = port.parents[1]
    work = port.parents[2]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--files', nargs='+', default=list(DEFAULT_FILES))
    parser.add_argument('--gxx', type=Path, default=work / 'dc-sdk/sh-elf/bin/sh-elf-g++.exe')
    parser.add_argument('--ar', type=Path, default=work / 'dc-sdk/sh-elf/bin/sh-elf-ar.exe')
    parser.add_argument('--host-gxx', type=Path, default=Path('C:/msys64/mingw64/bin/g++.exe'))
    parser.add_argument('--table-only', action='store_true', help='write the generated table and stop')
    parser.add_argument('--level', action='store_true',
                        help='LEVEL_FILES only, into build/mips2c-level, without the differential cases')
    args = parser.parse_args()
    goal_text = '\n'.join(p.read_text(encoding='utf-8', errors='replace')
                          for p in sorted((root / 'goal_src/jak1').rglob('*.gc')))
    all_types = (root / 'decompiler/config/jak1/all-types.gc').read_text(encoding='utf-8', errors='replace')
    if args.level:
        args.files = list(LEVEL_FILES)
    sources = [root / 'game/mips2c/jak1_functions' / f'{name}.cpp' for name in args.files]
    entries = []
    pp_names = set()
    for source in sources:
        found = [(namespace, name, signature(name, goal_text, all_types)) for namespace, name in registrations(source)]
        check_arguments(source, found)
        entries += found
        if re.search(r'\bs6\b', cpp_code(source.read_text(encoding='utf-8'))):
            pp_names.update(name for _, name, _ in found)
    registered = {name for _, name, _ in entries}
    typed = []
    for source in sources:
        for name in callees(source):
            if name in registered or any(name == n for n, _ in typed):
                continue
            sig = signature(name, goal_text, all_types)
            if 'float' in sig[0] or sig[1] == 'float':
                typed.append((name, sig))
    out = port / ('build/mips2c-level' if args.level else 'build/mips2c')
    out.mkdir(parents=True, exist_ok=True)
    (out / 'mips2c_dc_table.inc').write_bytes(table(entries, typed, pp_names).encode())
    for name, (a, r) in typed:
        print(f'GOAL callee {name}: ({" ".join(a)}) -> {r}')
    for _, name, (a, r) in entries:
        print(f'{name}: ({" ".join(a)}) -> {r}')
    if args.table_only:
        return
    # -ffp-contract=off: GCC would fuse a*b+c into SH-4 FMAC (one rounding); desktop
    # x86-64 rounds the product and the sum separately, as the translated VU code does.
    # -Os: about 30% less code than -O2 (837 KB of text for 21 files at -O2), which the
    # KOS heap needs while GAME.CGO loads; the differential cases still match bit for bit.
    flags = ['-std=gnu++20', '-Os', '-m4-single', '-ml', '-ffp-contract=off', '-ffunction-sections', '-fdata-sections',
             '-fno-exceptions', '-fno-rtti', '-D__forceinline=__attribute__((always_inline))', '-DFMT_HEADER_ONLY',
             f'-I{port / "mips2c_dc"}', f'-I{port}', f'-I{root}', f'-I{root / "third-party"}',
             f'-I{root / "third-party/fmt/include"}'] + (['-DDC_MIPS2C_LEVEL'] if args.level else [])
    objects = []
    for source in sources + [port / 'mips2c_dc.cpp']:
        obj = out / (source.stem + '.o')
        result = subprocess.run([str(args.gxx), *flags, *(([] if source.stem in LEVEL_SMALL_FILES else LEVEL_FLAGS) if args.level else HOT_FLAGS if source.stem in HOT_FILES else []), '-c', str(source), '-o', str(obj)],
                                capture_output=True, text=True)
        if result.returncode:
            sys.exit(f'{source.name} failed:\n' + '\n'.join(result.stderr.splitlines()[:20]))
        objects.append(obj)
    library = out / 'libdcmips2c.a'
    library.unlink(missing_ok=True)
    subprocess.run([str(args.ar), 'rcs', str(library), *map(str, objects)], check=True)
    print(f'{len(entries)} functions from {len(sources)} files -> {library.relative_to(port)}')
    if args.level:
        return
    # The animation case's data, from the user's own GAME.CGO when it is there
    # (anim_case_data.py); mips2c_cases.h leaves the case out without it.
    import anim_case_data
    cgo = anim_case_data.find_cgo()
    if cgo:
        anim_case_data.write_header(cgo)
    else:
        anim_case_data.HEADER.unlink(missing_ok=True)
    import mesh_case_data  # village1's collision meshes, the same way
    dgo = mesh_case_data.find_dgo()
    if dgo:
        mesh_case_data.write_header(dgo)
    else:
        mesh_case_data.HEADER.unlink(missing_ok=True)
    # The desktop-equivalent oracle for the differential cases (mips2c_cases.h).
    oracle = out / 'mips2c-oracle.exe'
    env = dict(os.environ, PATH=str(args.host_gxx.parent) + os.pathsep + os.environ.get('PATH', ''))
    result = subprocess.run([str(args.host_gxx), '-std=gnu++20', '-O2', '-msse4.1',
                             '-include', str(port / 'mips2c_dc/host_prefix.h'), f'-I{port}', f'-I{root}',
                             f'-I{root / "third-party"}', f'-I{root / "third-party/fmt/include"}', '-DFMT_HEADER_ONLY',
                             str(port / 'host_mips2c_oracle.cpp'), *map(str, sources), '-o', str(oracle)],
                            capture_output=True, text=True, env=env)
    if result.returncode:
        sys.exit('host oracle failed:\n' + '\n'.join(result.stderr.splitlines()[:20]))
    run = subprocess.run([str(oracle)], capture_output=True, text=True, env=env)
    if run.returncode:
        sys.exit(f'host oracle run failed ({run.returncode}): {run.stderr.strip()}')
    (out / 'mips2c_cases_expect.h').write_bytes(
        ('/* Generated by build_mips2c.py from the host oracle (AI-assisted). */\n' + run.stdout).encode())
    print(run.stdout.strip())


if __name__ == '__main__':
    main()
