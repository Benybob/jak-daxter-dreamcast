"""Send Jak to a continue point in the play ELF under Flycast and report (AI-assisted), ISC.

    python level_trip.py --flycast <flycast.exe> --goal maincave-start [--gdi] [--dump SYMBOL BYTES]...

The play ELF (jak-dc-level-play.elf) boots on Geyser Rock. At --goto-frame
the script writes the goal into dc_level_goto, which the ELF reads as a
continue point to start from. Jak stands there until --stop-frame, when the
script holds the end chord (A+B+X+Y+Start) and the ELF runs its checks. When
the checks finish, or the game frame stops advancing for --stall vblanks,
the script saves each --dump symbol's bytes and stops Flycast.

The report has the checks (passed of total, and the first failure's text),
the frames drawn, the renderer slab's peak and failures, and, when the slab
failed, its block map at the first failure with each holder's function
(dc_arena_slab_fail in arena_slab.c).

--time-from N restarts the draw timing at draw frame N and prints the
window's medians, stage averages, time by process and a sampling profile
(level_draw.c; profile_lines.py names one function's lines).

--gdi rebuilds build/play-gdi from build/level-disc (high-density area)
before the run. The console is flycast_profile's (stock unless
DC_FLYCAST_PROFILE says otherwise). Nothing from the run is kept outside
--output.
"""
import argparse
import bisect
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

import flycast_profile

HERE = Path(__file__).resolve().parent
END_CHORD = 1550  # flycast button mask: A, B, X, Y and Start
SLAB_MAP = 128
SLAB_FAIL_BYTES = 32 + SLAB_MAP * 8
HEAP_LOADS = 24
HEAP_WATCH_BYTES = 32 + HEAP_LOADS * 24
TIMING_BYTES = 1152
PROCESS_TIME_ROWS = 255  # goal_bridge.h DC_PROCESS_TIME_ROWS
PROCESS_TIME_BYTES = 8 + PROCESS_TIME_ROWS * 32 + 4
PROFILE_BYTES = 24 + 192 * 36 + 8
PROFILE_PCS_BYTES = 2048 * 8
STAGES = ('samp', 'cell', 'wind', 'base', 'prep', 'modl', 'rdy', 'OP', 'PT', 'TR', 'TA', 'rend', 'logc', 'mdrw', 'disp')

LUA = r'''
local OUT=OUTDIR
local BACKEND,METRICS,GOTO,TRACE=BACKEND_ADDR,METRICS_ADDR,GOTO_ADDR,TRACE_ADDR
local WALK=WALK_POINT
local PRESSES=PRESS_LIST
local function rf(a) return string.unpack('<f',string.pack('<I4',flycast.memory.read32(a))) end
local GOAL,GOTOF,STOPF,STALL=GOAL_NAME,GOTO_FRAME,STOP_FRAME,STALL_VBLANKS
local DUMPS=DUMP_LIST
local STALLRAM=STALL_RAM
local TIMEFROM,TIMEADDR=TIME_FROM,TIME_ADDR
local FOCUS,FOCUSADDR=FOCUS_NAME,FOCUS_ADDR
local CALLERS,CALLERSADDR=CALLER_RANGES,CALLERS_ADDR
local SHOTS=SHOT_FRAMES
local POKES,poked=POKE_LIST,false
local shot={}
local function capture(name)
  local control=flycast.memory.read32(0xa05f8044)
  if ((control >> 2)&3)~=1 then return end
  local offset=flycast.memory.read32(0xa05f8050)&0x7fffff
  local f=assert(io.open(OUT..'/'..name..'.ppm','wb'))
  f:write('P6'..string.char(10)..'640 480'..string.char(10)..'255'..string.char(10))
  for y=0,479 do
    local row={}
    for x=0,639 do
      local c=flycast.memory.read16(0xa5000000+offset+(y*640+x)*2)
      row[#row+1]=string.char(math.floor(((c >> 11)&31)*255/31),math.floor(((c >> 5)&63)*255/63),math.floor((c&31)*255/31))
    end
    f:write(table.concat(row))
  end
  f:close()
end
local timeset=false
local TRACES=TRACE_LIST
local traced=-1
local went,finished,after,lastf,still=false,false,0,-1,0
local function save(why)
  for _,d in ipairs(DUMPS) do
    local m=assert(io.open(OUT..'/'..d[1]..'.bin','wb'))
    for i=0,d[3]-1 do m:write(string.char(flycast.memory.read8(d[2]+i))) end
    m:close()
  end
  if STALLRAM and why:sub(1,5)=='stall' then
    local m=assert(io.open(OUT..'/ram.bin','wb'))
    for page=0,4095 do
      local row={}
      for i=0,1023 do row[i+1]=string.pack('<I4',flycast.memory.read32(0x8c000000+page*4096+i*4)) end
      m:write(table.concat(row))
    end
    m:close()
  end
  local t=assert(io.open(OUT..'/done.txt','w')); t:write(why); t:close()
  finished=true
end
local function vblank()
  if finished or flycast.memory.read32(BACKEND)~=0x34485347 then return end
  local f=flycast.memory.read32(METRICS)
  local s=flycast.memory.read32(BACKEND+8)
  if s==2 or s==3 then after=after+1; if after==4 then save('done') end; return end
  if f==lastf then still=still+1 else lastf=f; still=0 end
  if f>0 and not poked then poked=true; for _,p in ipairs(POKES) do flycast.memory.write32(p[1],p[2]) end end
  if TIMEFROM>0 and f>0 and not timeset then timeset=true; flycast.memory.write32(TIMEADDR,TIMEFROM)
    for i=1,#FOCUS do flycast.memory.write8(FOCUSADDR+i-1,FOCUS:byte(i)) end
    for i,r in ipairs(CALLERS) do flycast.memory.write32(CALLERSADDR+8*(i-1),r[1]); flycast.memory.write32(CALLERSADDR+8*(i-1)+4,r[2]) end end
  if #TRACES>0 and f~=traced then traced=f
    local t=assert(io.open(OUT..'/trace.txt','a')); local line=tostring(f)
    for _,a in ipairs(TRACES) do line=line..' '..flycast.memory.read32(a) end
    t:write(line..string.char(10)); t:close() end
  if f>100 and still>=STALL then save('stall '..f); return end
  if GOAL~='' and f>=GOTOF and not went then
    went=true
    for i=2,#GOAL do flycast.memory.write8(GOTO+i-1,GOAL:byte(i)) end
    flycast.memory.write8(GOTO+#GOAL,0); flycast.memory.write8(GOTO,GOAL:byte(1))
  end
  for _,n in ipairs(SHOTS) do if f>=n and not shot[n] then shot[n]=true; capture('shot-'..n) end end
  for _,p in ipairs(PRESSES) do
    if f>=p[1] and f<p[1]+p[3] and not p.down then p.down=true; flycast.input.pressButtons(1,p[2]) end
    if f>=p[1]+p[3] and p.down and not p.up then p.up=true; flycast.input.releaseButtons(1,p[2]) end end
  if f>=STOPF then flycast.input.pressButtons(1,END_CHORD) end
end
-- --walk: steer Jak toward a point (game units / 4096) with the stick, jumping
-- every 40 frames, from the frame after the goto until --stop-frame.
local lastpos,detour,side=nil,0,1
local function overlay()
  if finished or WALK==nil or flycast.memory.read32(BACKEND)~=0x34485347 then return end
  local f=flycast.memory.read32(METRICS)
  local x,y=0,0
  if f>=GOTOF+60 and f<STOPF then
    local jx,jz=rf(TRACE+44)/4096,rf(TRACE+52)/4096
    local yaw=rf(METRICS+84)
    local dx,dz=WALK[1]-jx,WALK[2]-jz
    local d=math.sqrt(dx*dx+dz*dz)
    if d>3 then
      if f%20==0 then
        if lastpos and math.sqrt((jx-lastpos[1])^2+(jz-lastpos[2])^2)<1.0 and f>=detour then detour=f+30; side=-side end
        lastpos={jx,jz}
      end
      if f<detour then dx,dz=-side*dz,side*dx end
      local fx,fz=-math.sin(yaw),math.cos(yaw)
      local rx,rz=-math.cos(yaw),-math.sin(yaw)
      y=math.floor(-32767*(dx*fx+dz*fz)/d); x=math.floor(32767*(dx*rx+dz*rz)/d)
    end
    if f%40<4 then flycast.input.pressButtons(1,4) else flycast.input.releaseButtons(1,4) end
  end
  flycast.input.setAxis(1,1,x); flycast.input.setAxis(1,2,y)
end
flycast_callbacks={vblank=vblank,overlay=overlay}
'''


def symbols(nm, elf):
    """name -> (address, size) for every sized symbol, and a sorted code index."""
    table, code = {}, []
    for line in subprocess.check_output([str(nm), '-S', str(elf)], text=True).splitlines():
        parts = line.split()
        if len(parts) == 4:
            address, size, kind, name = int(parts[0], 16), int(parts[1], 16), parts[2], parts[3]
            table[name.lstrip('_')] = (address, size)
            if kind in 'tTW':
                code.append((address, size, name.lstrip('_')))
    code.sort()
    return table, code


def function_at(code, address):
    i = bisect.bisect_right([c[0] for c in code], address) - 1
    if i >= 0 and code[i][0] <= address < code[i][0] + max(code[i][1], 2):
        return f'{code[i][2]}+{address - code[i][0]:#x}'
    return f'{address:#x}'


def slab_report(data, code, what='failure'):
    request, caller, free_total, largest, free_blocks, busy_blocks, mapped, _ = struct.unpack_from('<8I', data)
    lines = [f'slab {what}: request {request} from {function_at(code, caller)}; '
             f'free {free_total} in {free_blocks} holes, largest {largest}; {busy_blocks} busy blocks']
    holders = {}
    for i in range(min(mapped, SLAB_MAP)):
        word, who = struct.unpack_from('<2I', data, 32 + 8 * i)
        busy, size = word >> 31, word & 0x7fffffff
        name = function_at(code, who).split('+')[0] if busy else '(free)'
        lines.append(f'  {i:3} {"busy" if busy else "free"} {size:8} {name}')
        if busy:
            count, total = holders.get(name, (0, 0))
            holders[name] = (count + 1, total + size)
    if mapped > SLAB_MAP:
        lines.append(f'  ... {mapped - SLAB_MAP} more blocks')
    lines.append('holders by bytes:')
    for name, (count, total) in sorted(holders.items(), key=lambda kv: -kv[1][1]):
        lines.append(f'  {total:8} in {count:3}  {name}')
    return '\n'.join(lines)


def timing_report(data):
    frames, start = struct.unpack_from('<2I', data)
    sums = struct.unpack_from('<15I', data, 8)
    maxima = struct.unpack_from('<15I', data, 68)
    draw = struct.unpack_from('<96I', data, 128)
    goal = struct.unpack_from('<96I', data, 512)
    n = min(frames - start, 96)
    if n <= 0:
        return 'timing: no frames in the window'
    med = lambda v: sorted(v[:n])[n // 2] / 1000
    f = frames - start
    lines = [f'timing: draw frames {start} to {frames - 1}; median logic {med(goal):.1f} ms, '
             f'draw {med(draw):.1f} ms, frame {med([a + b for a, b in zip(goal, draw)]):.1f} ms']
    lines.append('  average ' + '  '.join(f'{STAGES[k]} {sums[k] / f / 1000:.1f}' for k in range(15)))
    lines.append('  max     ' + '  '.join(f'{STAGES[k]} {maxima[k] / 1000:.1f}' for k in range(15)))
    if len(data) >= 1152:
        inst = struct.unpack_from('<3I', data, 1128)
        base = struct.unpack_from('<3I', data, 1140)
        lines.append('  instances OP/PT/TR ' + ' '.join(f'{v / f / 1000:.1f}' for v in inst)
                     + '  terrain ' + ' '.join(f'{v / f / 1000:.1f}' for v in base))
    return chr(10).join(lines)


def process_report(data, frames):
    count, other = struct.unpack_from('<2I', data)
    rows = []
    for i in range(min(count, PROCESS_TIME_ROWS)):
        _, us, calls = struct.unpack_from('<3I', data, 8 + 32 * i)
        text = data[8 + 32 * i + 12:8 + 32 * i + 32].split(b'\x00')[0].decode('latin-1')
        rows.append((us, calls, text))
    rows.sort(reverse=True)
    total = sum(r[0] for r in rows) + other
    lines = [f'processes: {total / max(frames, 1) / 1000:.1f} ms a frame in {count} names (other {other / max(frames, 1) / 1000:.1f})']
    for us, calls, text in rows[:25]:
        lines.append(f'  {us / max(frames, 1) / 1000:6.2f} ms  {calls / max(frames, 1):5.1f} runs  {text}')
    return chr(10).join(lines)


def profile_report(data, pcs, code):
    state, samples, lost, goal, unnamed, functions = struct.unpack_from('<6I', data)
    if state != 2 or not samples:
        return f'profile: state {state}, {samples} samples (not finished)'
    rows = {}
    for i in range(min(functions, 192)):
        _, count = struct.unpack_from('<2I', data, 24 + 36 * i)
        name = data[24 + 36 * i + 8:24 + 36 * i + 36].split(bytes(1))[0].decode('latin-1') or '(unnamed GOAL)'
        rows['GOAL ' + name] = rows.get('GOAL ' + name, 0) + count
    for i in range(2048):
        key, count = struct.unpack_from('<I', pcs, 4 * i)[0], struct.unpack_from('<I', pcs, 8192 + 4 * i)[0]
        if key and count:
            name = function_at(code, (key << 5) & 0xffffffff).split('+')[0]
            if key >> 31:
                name = 'leaf from ' + name
            rows[name] = rows.get(name, 0) + count
    lines = [f'profile: {samples} samples, {lost} lost; GOAL code {100 * goal / samples:.1f}% '
             f'({functions} functions, {100 * unnamed / samples:.1f}% unnamed)']
    for name, count in sorted(rows.items(), key=lambda kv: -kv[1])[:40]:
        lines.append(f'  {100 * count / samples:5.1f}%  {name}')
    return chr(10).join(lines)


def heap_report(data):
    low, low_frame, samples, loads = struct.unpack_from('<4I', data)
    lines = [f'KOS heap: low water {low} at frame {low_frame} ({samples} samples)']
    for i in range(min(loads, HEAP_LOADS)):
        free, largest, frame = struct.unpack_from('<3I', data, 32 + 24 * i)
        name = data[32 + 24 * i + 12:32 + 24 * i + 24].split(b'\0')[0].decode('latin-1')
        lines.append(f'  {name:<10} at frame {frame:5}: free {free:8}, largest block {largest:8}')
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--flycast', type=Path, required=True)
    parser.add_argument('--elf', type=Path, default=HERE / 'jak-dc-level-play.elf')
    parser.add_argument('--nm', type=Path, default=HERE.parents[3] / 'dc-sdk/sh-elf/bin/sh-elf-nm.exe')
    parser.add_argument('--goal', default='', help='continue point name, e.g. maincave-start')
    parser.add_argument('--goto-frame', type=int, default=150)
    parser.add_argument('--stop-frame', type=int, default=900)
    parser.add_argument('--stall', type=int, default=9000,
                        help='vblanks without a new game frame (a level load is one frame: 2 to 3 s; at boot it was 51 s, 3060, before the disc read-ahead)')
    parser.add_argument('--stall-ram', action='store_true', help='on a stall, write the 16 MB of RAM to ram.bin')
    parser.add_argument('--walk', help='X,Z: steer Jak toward this point (metres) after the goto')
    parser.add_argument('--trace', action='append', default=[], metavar='SYMBOL[:OFFSET]',
                        help='write this word to trace.txt at every new game frame')
    parser.add_argument('--audio', action='store_true',
                        help="capture what Flycast plays to sdlaudio.raw (SDL's disk driver: 16-bit stereo 44.1 kHz)")
    parser.add_argument('--poke', nargs=2, action='append', default=[], metavar=('SYMBOL[:OFFSET]', 'VALUE'),
                        help='write a 32-bit word once the game counts frames')
    parser.add_argument('--press', action='append', default=[], metavar='FRAME:BUTTONS[:FRAMES]',
                        help='hold flycast buttons (Start 8, A 4, B 2, X 1024, Y 512, D-pad up 16, down 32) from game frame FRAME, 4 frames by default')
    parser.add_argument('--dump', nargs=2, action='append', default=[], metavar=('SYMBOL', 'BYTES'))
    parser.add_argument('--time-from', type=int, default=0,
                        help='draw frame where dc_level_frame_timing starts; prints its report')
    parser.add_argument('--caller-of', action='append', default=[], metavar='FUNCTION',
                        help="with --time-from: charge this function's samples to its caller (up to 8)")
    parser.add_argument('--shot', type=int, action='append', default=[], metavar='FRAME',
                        help='save the framebuffer at this frame as shot-FRAME.ppm (emulated framebuffer on)')
    parser.add_argument('--focus', default='', help="with --time-from: profile only this process's samples ('-': those outside processes and the draw; '+': the draw alone)")
    parser.add_argument('--gdi', action='store_true', help='rebuild build/play-gdi first')
    parser.add_argument('--ip-template', type=Path, default=HERE.parents[2] / 'kos-source/utils/makeip/rsrc/templates/ip.tmpl')
    parser.add_argument('--output', type=Path, default=HERE / 'build/trip')
    parser.add_argument('--gdi-folder', type=Path, default=HERE / 'build/play-gdi',
                        help='the boot GDI folder (--gdi builds it there); another lets two runs proceed side by side')
    parser.add_argument('--timeout', type=float, default=900)
    parser.add_argument('--image', default='',
                        help="boot this instead of the GDI: a .cue or .cdi, or a drive letter such as D: (Flycast reads the disc through libcdio)")
    args = parser.parse_args()

    gdi = args.gdi_folder.resolve() / 'jak-arena.gdi'
    if args.gdi:
        subprocess.run([sys.executable, str(HERE / 'make_boot_gdi.py'), str(args.elf), '--ip-template', str(args.ip_template),
                        '--staged', str(HERE / 'build/level-disc'), '--require', 'TRAINING.DGO', '--high-density',
                        '--output', str(gdi.parent)], check=True, stdout=subprocess.DEVNULL)
    table, code = symbols(args.nm, args.elf)
    for need in ('dc_backend', 'dc_level_draw_metrics', 'dc_level_goto', 'dc_level_target_trace'):
        if need not in table:
            parser.error(f'{need} is not in {args.elf}')
    dumps = [('dc_backend', 128), ('dc_level_draw_metrics', 32)]
    for name in ('dc_arena_slab_fail', 'dc_arena_slab_peak'):
        if name in table:
            dumps.append((name, SLAB_FAIL_BYTES))
    if 'dc_level_heap_watch' in table:
        dumps.append(('dc_level_heap_watch', HEAP_WATCH_BYTES))
    if args.time_from:
        dumps.append(('dc_level_frame_timing', TIMING_BYTES))
        if 'dc_goal_process_time' in table:
            dumps.append(('dc_goal_process_time', PROCESS_TIME_BYTES))
        if 'dc_level_profile' in table:
            dumps += [('dc_level_profile', PROFILE_BYTES), ('dc_level_profile_pcs', PROFILE_PCS_BYTES)]
    dumps += [(name, int(size)) for name, size in args.dump]
    for name, _ in dumps:
        if name not in table:
            parser.error(f'{name} is not in {args.elf}')

    out = args.output.resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    lua = (LUA.replace('OUTDIR', json.dumps(out.as_posix()))
           .replace('BACKEND_ADDR', str(table['dc_backend'][0]))
           .replace('METRICS_ADDR', str(table['dc_level_draw_metrics'][0]))
           .replace('GOTO_ADDR', str(table['dc_level_goto'][0]))
           .replace('TRACE_ADDR', str(table['dc_level_target_trace'][0]))
           .replace('WALK_POINT', '{%s}' % args.walk if args.walk else 'nil')
           .replace('PRESS_LIST', '{' + ','.join('{%d,%d,%d}' % tuple(int(v, 0) for v in (p.split(':') + ['4'])[:3]) for p in args.press) + '}')
           .replace('GOAL_NAME', json.dumps(args.goal)).replace('GOTO_FRAME', str(args.goto_frame))
           .replace('STALL_RAM', 'true' if args.stall_ram else 'false').replace('STOP_FRAME', str(args.stop_frame)).replace('STALL_VBLANKS', str(args.stall))
           .replace('END_CHORD', str(END_CHORD))
           .replace('TIME_FROM', str(args.time_from))
           .replace('FOCUS_NAME', json.dumps(args.focus[:19]))
           .replace('CALLER_RANGES', '{' + ','.join('{%d,%d}' % (table[f][0], table[f][0] + table[f][1]) for f in args.caller_of[:8]) + '}')
           .replace('POKE_LIST', '{' + ','.join('{%d,%d}' % (table[p.split(':')[0]][0] + int(p.split(':')[1] if ':' in p else 0), int(v, 0)) for p, v in args.poke) + '}')
           .replace('SHOT_FRAMES', '{' + ','.join(str(n) for n in args.shot) + '}')
           .replace('CALLERS_ADDR', str(table.get('dc_level_profile_callers', (0, 0))[0]))
           .replace('FOCUS_ADDR', str(table.get('dc_goal_profile_focus', (0, 0))[0]))
           .replace('TIME_ADDR', str(table.get('dc_level_time_from', (0, 0))[0]))
           .replace('TRACE_LIST', '{' + ','.join(str(table[t.split(':')[0]][0] + int(t.split(':')[1] if ':' in t else 0)) for t in args.trace) + '}')
           .replace('DUMP_LIST', '{' + ','.join('{%s,%d,%d}' % (json.dumps(n), table[n][0], b) for n, b in dumps) + '}'))
    (out / 'trip.lua').write_text(lua)
    exe = out / 'flycast.exe'
    shutil.copy2(args.flycast, exe)
    startup = None
    if os.name == 'nt':
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 0
    command = [str(exe), '-config', 'config:UseReios=yes', *flycast_profile.config(),
               '-config', 'config:Debug.SerialConsoleEnabled=no', '-config', 'config:LuaFileName=trip.lua',
               *(['-config', 'config:rend.EmulateFramebuffer=yes'] if args.shot else []),
               '-config', 'audio:backend=' + ('sdl2' if args.audio else 'null'), '-config', 'log:LogToFile=yes', args.image or str(gdi)]
    env = dict(os.environ, SDL_AUDIODRIVER='disk', SDL_AUDIO_DRIVER='disk') if args.audio else None
    # SDL's disk driver at its own real-time pace: with SDL_DISKAUDIODELAY=0 it
    # writes as fast as it can, 26 GB in one 7-minute run.
    done = out / 'done.txt'
    with (out / 'frontend.log').open('w') as log:
        process = subprocess.Popen(command, cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, startupinfo=startup)
        try:
            deadline = time.monotonic() + args.timeout
            raw_path = out / 'sdlaudio.raw'
            while process.poll() is None and time.monotonic() < deadline and not done.is_file():
                if args.audio and raw_path.is_file() and raw_path.stat().st_size > (1 << 30):
                    print('audio capture passed 1 GB: stopped', file=sys.stderr)
                    break
                time.sleep(0.5)
            time.sleep(1)
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
    if not done.is_file():
        sys.exit('FAIL: the run did not finish (no done.txt)')
    backend = (out / 'dc_backend.bin').read_bytes()
    _, _, state, total, passed, failed = struct.unpack_from('<6I', backend)
    text = backend[52:124].split(b'\0')[0].decode('latin-1')
    metrics = struct.unpack_from('<8I', (out / 'dc_level_draw_metrics.bin').read_bytes())
    print(f'{args.goal or "(no goal)"}: {done.read_text()}; checks {passed}/{total}'
          + (f'; first failure {failed}: {text}' if passed != total or state == 3 else ''))
    print(f'frames {metrics[0]} drawn {metrics[2]} slab peak {metrics[3]} slab failures {metrics[4]}')
    if args.time_from and (out / 'dc_level_frame_timing.bin').is_file():
        timing = (out / 'dc_level_frame_timing.bin').read_bytes()
        print(timing_report(timing))
        if (out / 'dc_goal_process_time.bin').is_file():
            frames, start = struct.unpack_from('<2I', timing)
            print(process_report((out / 'dc_goal_process_time.bin').read_bytes(), frames - start))
        if (out / 'dc_level_profile.bin').is_file():
            print(profile_report((out / 'dc_level_profile.bin').read_bytes(),
                                 (out / 'dc_level_profile_pcs.bin').read_bytes(), code))
    if metrics[4] and (out / 'dc_arena_slab_fail.bin').is_file():
        report = slab_report((out / 'dc_arena_slab_fail.bin').read_bytes(), code)
        (out / 'slab_failure.txt').write_text(report + '\n')
        print(report)
    peak = out / 'dc_arena_slab_peak.bin'
    if peak.is_file():
        (out / 'slab_peak.txt').write_text(slab_report(peak.read_bytes(), code, 'peak') + '\n')
        print('peak map in', out / 'slab_peak.txt')
    raw = out / 'sdlaudio.raw'
    if args.audio and raw.is_file() and raw.stat().st_size < (1 << 30):
        import array
        frames = loud = peak = 0
        with raw.open('rb') as f:
            while block := f.read(1 << 20):
                pcm = array.array('h', block[:len(block) // 4 * 4])[0::2]
                frames += len(pcm)
                loud += sum(1 for x in pcm if x > 800 or x < -800)
                peak = max(peak, max(pcm, default=0), -min(pcm, default=0))
        print(f'audio: {frames / 44100:.1f} s captured, {loud / 44100:.2f} s above 800, peak {peak}')
    heap = out / 'dc_level_heap_watch.bin'
    if heap.is_file():
        print(heap_report(heap.read_bytes()))
    return 0 if passed == total and state == 2 else 1


if __name__ == '__main__':
    sys.exit(main())
