"""Offline full-codebook VQ for square twiddled ARGB1555 (AI-assisted)."""
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

def payload_size(width,height):
    # Rectangles too (AI-assisted): a codebook vector is four consecutive
    # twiddled pixels, a 2x2 block in any power-of-two layout.
    if any(side<8 or side>512 or side&(side-1) for side in (width,height)):
        raise ValueError('VQ requires power-of-two sides from 8 to 512')
    return (2048+width*height//4+31)&~31

def decode(data,width,height):
    if len(data)!=payload_size(width,height): raise ValueError('invalid VQ payload size')
    return b''.join(data[index*8:index*8+8] for index in data[2048:2048+width*height//4])

def encode(raw,width,height,executable=None):
    size=payload_size(width,height)
    if len(raw)!=width*height*2: raise ValueError('invalid ARGB1555 input size')
    port=Path(__file__).resolve().parent
    executable=Path(executable) if executable else port/'build'/('vq-encode.exe' if sys.platform=='win32' else 'vq-encode')
    if not executable.is_file(): raise ValueError('build the offline VQ encoder with build_host_windows.ps1 or make host')
    with tempfile.TemporaryDirectory() as directory:
        root=Path(directory); source=root/'input.bin'; destination=root/'output.bin'
        source.write_bytes(raw)
        subprocess.run([str(executable),str(source),str(destination)],check=True,capture_output=True)
        result=destination.read_bytes()
    if len(result)!=2048+width*height//4: raise ValueError('offline VQ encoder returned an invalid size')
    result+=b'\0'*(size-len(result))
    restored=decode(result,width,height)
    squared=alpha=0
    for (a,),(b,) in zip(struct.iter_unpack('<H',raw),struct.iter_unpack('<H',restored)):
        alpha+=bool((a^b)&0x8000)
        squared+=sum((((a>>shift)&31)-((b>>shift)&31))**2 for shift in (0,5,10))
    if alpha: raise ValueError('VQ alpha pattern changed')
    mse=squared/(width*height*3)
    return result,{'raw_bytes':len(raw),'vq_bytes':len(result),'rgb5_mse':mse,
                   'rgb5_psnr_db':10*math.log10(31*31/mse) if mse else None,
                   'lossless':not squared,'alpha_mismatches':alpha}

# Mipmapped VQ (AI-assisted). The PVR mipmaps square textures only. One
# codebook serves every level; the index bytes follow it from the 1x1 level
# up, after six bytes of padding: the level of side 2**k starts MIP_POINT[k]
# bytes after the codebook (the PVR's VQ mipmap offsets, as Flycast decodes
# them). The 1x1 level is a codebook vector of four equal pixels. A level of a
# square twiddled texture is its parent with each 2x2 block (four consecutive
# pixels) averaged: alpha by majority, colour by the rounded mean.
MIP_POINT=(0x6,0x7,0x8,0xC,0x1C,0x5C,0x15C,0x55C,0x155C,0x555C,0x1555C)

def mip_payload_size(side):
    if side<8 or side>512 or side&(side-1):
        raise ValueError('mipmapped VQ requires a square power-of-two side from 8 to 512')
    return (2048+MIP_POINT[side.bit_length()-1]+side*side//4+31)&~31

def average_blocks(raw):
    """A square twiddled ARGB1555 level at half the side."""
    out=bytearray(len(raw)//4)
    for i in range(len(raw)//8):
        px=struct.unpack_from('<4H',raw,8*i)
        a=1 if sum(p>>15 for p in px)>=2 else 0
        c=[(sum((p>>shift)&31 for p in px)+2)//4 for shift in (10,5,0)]
        struct.pack_into('<H',out,2*i,a<<15|c[0]<<10|c[1]<<5|c[2])
    return bytes(out)

def encode_mipmapped(levels,executable=None):
    """levels: {side: square twiddled ARGB1555} for every side from 8 to the top;
    the 4, 2 and 1 levels are averaged from the 8. Returns the payload."""
    top=max(levels)
    size=mip_payload_size(top)
    chain=dict(levels)
    for side in (4,2,1):
        chain[side]=average_blocks(chain[side*2])
    for side,raw in chain.items():
        if len(raw)!=side*side*2: raise ValueError('invalid mip level size')
    sides=[1<<k for k in range(top.bit_length())]
    vectors=chain[1]*4+b''.join(chain[side] for side in sides[1:])
    port=Path(__file__).resolve().parent
    executable=Path(executable) if executable else port/'build'/('vq-encode.exe' if sys.platform=='win32' else 'vq-encode')
    if not executable.is_file(): raise ValueError('build the offline VQ encoder with build_host_windows.ps1 or make host')
    with tempfile.TemporaryDirectory() as directory:
        root=Path(directory); source=root/'input.bin'; destination=root/'output.bin'
        source.write_bytes(vectors)
        subprocess.run([str(executable),str(source),str(destination)],check=True,capture_output=True)
        result=destination.read_bytes()
    count=len(vectors)//8
    if len(result)!=2048+count: raise ValueError('offline VQ encoder returned an invalid size')
    book,labels=result[:2048],result[2048:]
    for i in range(count):
        a=struct.unpack_from('<4H',vectors,8*i);b=struct.unpack_from('<4H',book,8*labels[i])
        if any((x^y)&0x8000 for x,y in zip(a,b)): raise ValueError('VQ alpha pattern changed')
    payload=book+bytes(6)+labels
    if len(payload)!=2048+MIP_POINT[top.bit_length()-1]+top*top//4: raise ValueError('mip chain size')
    return payload+bytes(size-len(payload))
