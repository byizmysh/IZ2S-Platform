#!/usr/bin/env python3
"""Render old/new menu SPIR-V on a real host GPU and compare full-size pixels.

Usage: shader-scenes.py BASE_SOURCE CANDIDATE_FRAGMENT OUTPUT
Fixtures use the release fonts and synthetic catalog records, not user data.
This verifies rendering only; it is not a console or input/launch regression.
"""
import hashlib, importlib.util, json, os, struct, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

base, fragment, out = map(lambda x: Path(x).resolve(), sys.argv[1:])
out.mkdir(parents=True, exist_ok=True)
here = Path(__file__).resolve().parent
def run(args, **kw):
    return subprocess.run(list(map(str, args)), check=True, capture_output=True, **kw)
def section(data, index):
    start, size = struct.unpack_from('<II', data, 176+16*index)
    return data[start:start+size]
def u(data, at, *values): struct.pack_into('<'+'I'*len(values), data, at, *values)
def f(data, at, *values): struct.pack_into('<'+'f'*len(values), data, at, *values)
def au(data, word, *values): u(data, word*4, *values)
def af(data, word, *values): f(data, word*4, *values)
def text(data, at, value): data[at:at+len(value)]=value

run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror', here/'shader-render.c','-lvulkan','-o',out/'render'])
iza=(base/'engines/iz2s-core/runtime/package/iz2s/izlauncher.iza').read_bytes()
layers=json.loads((fragment/'layers.json').read_text()) if fragment.is_dir() else None
for name, code in [('baseline',section(iza,3)),('candidate',b'' if layers else fragment.read_bytes())]:
    folder=out/name;folder.mkdir(exist_ok=True)
    (folder/'launcher.vert.spv').write_bytes(section(iza,2))
    (folder/'launcher.frag.spv').write_bytes(code)
    if name=='candidate' and layers:
        (folder/'layers.txt').write_text(''.join(' '.join(map(str,[layer['vertices'],*layer.get('scissor',[0,0,1920,1080])]))+'\n' for layer in layers))
        for index,layer in enumerate(layers):
            (folder/f'launcher-{index:02}.frag.spv').write_bytes((fragment/layer['file']).read_bytes())
            (folder/f'launcher-{index:02}.vert.spv').write_bytes((fragment/layer['vertex']).read_bytes())
spec=importlib.util.spec_from_file_location('romfs', base/'sources/run32-launcher/build-romfs.py')
romfs=importlib.util.module_from_spec(spec);spec.loader.exec_module(romfs)
resources=romfs.unpack((base/'engines/iz2s-core/runtime/package/iz2s/izlauncher.romfs').read_bytes())
atlas=bytearray(8*1024*1024)
text(atlas,0,resources['menu/legacy-atlas.bin'])
text(atlas,65536,resources['menu/type-atlas.bin'])
font=ImageFont.truetype(str(base/'language/fonts/DejaVuSans-Bold.ttf'),25)
for slot in list(range(33))+[-1]:
    word=524288+slot*32768 if slot>=0 else 0x1c0000//4
    title=Image.new('L',(512,64));ImageDraw.Draw(title).text((0,-2),f'IZ2S app {slot} ЯΩ',font=font,fill=255)
    text(atlas,word*4,title.tobytes())
    # Distinct RGBA icon and complete valid metadata for both SD and RAM entries.
    icon=np.zeros((96,96,4),dtype=np.uint8)
    y,x=np.mgrid[:96,:96];icon[:,:,0]=(x*2+slot*13)%256;icon[:,:,1]=(y*2)%256
    icon[:,:,2]=160;icon[:,:,3]=np.where((x-48)**2+(y-48)**2<45**2,255,0)
    text(atlas,(word+16384)*4,icon.tobytes())
    au(atlas,word+25600,230,38,220,48,4,0,0)
    text(atlas,(word+25608)*4,b'izpsx\0')
    au(atlas,word+25627,1,0x44534453 if slot%2 else 0,0,0x314f524e if slot%3 else 0,1 if slot%3 else 0,0x32465454)
    text(atlas,(0xf0200//4+max(slot,0)*4)*4,b'0.4.2\0')
au(atlas,0xf0080//4,0x495a434b,12*60+34,0x495a4254,75)
anim=0xf0100//4
au(atlas,anim,0x49325549);af(atlas,anim+4,.63,.55,.99,.37)
af(atlas,anim+8,1.0);af(atlas,anim+44,.6)
state=bytearray(1024);f(state,64,1.25,0,0,0);u(state,112,15,0,0,0)
u(state,832,16,0,0,0)
scenes=[]
def add(name, state_edits=(), atlas_edits=(), state_floats=(), atlas_floats=()):
    s,a=bytearray(state),bytearray(atlas)
    for at,v in state_edits:u(s,at,*v)
    for at,v in atlas_edits:au(a,at,*v)
    for at,v in state_floats:f(s,at,*v)
    for at,v in atlas_floats:af(a,at,*v)
    scenes.append((name,s,a))
add('catalog')
for minute in [0, 9*60+8, 23*60+59, 1440]:
    add(f'clock-{minute}',atlas_edits=[(0xf0080//4,(0x495a434b,minute))])
add('clock-unavailable',atlas_edits=[(0xf0080//4,(0,0))])
for phase in [0.0,10.0,628.3185]:
    add(f'wave-{phase}',atlas_edits=[(0xf00c0//4,(0x495a5756,))],
        atlas_floats=[(0xf00c4//4,(phase,))])
add('empty',[(112,(0,))])
add('scroll',[(80,(8,)),(880+11*4,(8,))],state_floats=[(816,(6.4,)),(880+13*4,(104.5,))])
add('search',[(884,(1,4,0x74736574,0,0,0,38))])
add('no-match',[(880+10*4,(0,)),(880+19*4,(0x464f4355,))])
add('nro-preview',[(880+14*4,(2,))])
add('remove-sd',[(880+15*4,(2,))])
add('remove-ram',[(880+16*4,(1,))])
add('remove-error',[(880+18*4,(1,))])
add('install',[(800,(1,1,0,0)),(784,(2,2,0,0xffffffff))])
for error in range(1,12):add(f'launch-error-{error}',[(92,(error,))])
for phase,percent in [(1,0),(4,57),(6,101),(7,0)]:
    add(f'progress-{phase}',atlas_edits=[(0x120000//4,(0x495a5031,1,phase,percent))])
    for row in range(3):au(scenes[-1][2],0x120000//4+16+row*64,*map(ord,'Reading application files...'))
add('toast',atlas_edits=[(0x1f0000//4,(0x495a4e31,0,0,0))],atlas_floats=[(0x1f0000//4+4,(2.5,))])
core=(0x704000-1024)//4;grid=core+24577;pc=(0x704000+98324+1024*48-40-1024)//4
add('network',atlas_edits=[(grid,(0x495a4752,)),(core+37289,(1,)),(pc,(0x314c4350,2))],atlas_floats=[(anim+41,(1.0,))])
add('status',atlas_edits=[((0x7e0000-1024)//4,(0x495a5238,1,1,0,3,7,60,99,1))])
for phase in [.1,.5,.9]:add(f'launch-transition-{phase}',state_floats=[(960,(phase,1.0))])

if layers:
    # Exercise conservative raster bounds, source variants, clipping during
    # scrolling, and overlapping overlays rather than only the default rail.
    for kind in range(7):
        add(f'cover-{kind}',[(80,(kind,)),(880+11*4,(kind,))],
            atlas_edits=[(524288+kind*32768+25608,(0,))],
            atlas_floats=[(anim+8+kind,(.65,))],state_floats=[(816,(max(0,kind-4)+.35,))])
    # Every actual 15-frame launch phase, plus the old shared-diagonal region
    # at different selected positions and scroll offsets. Render both return
    # fades and expansion, including transitions immediately at their endpoints.
    for selection in [0,7,14]:
        for step in range(16):
            add(f'expand-{selection}-{step}',[(80,(selection,)),(880+11*4,(selection,))],
                state_floats=[(960,(step/15.0,1.0)),(816,(float(max(0,selection-3)),)),
                              (880+13*4,(0.0 if selection==0 else 110.0,))])
    for step in range(16):
        add(f'return-fade-{step}',state_floats=[(960,(step/15.0,0.0))])
    history=0xf0000//4
    for scroll in [18.5,110.0,223.0]:
        add(f'history-scroll-{scroll}',atlas_edits=[(history,(0x50534143,6)),
            (history+4,(99,0,1,0,1,0,55,0,2,0,101))],state_floats=[(880+13*4,(scroll,))])
        word=0x100000//4
        # All rows populated with deterministic grayscale glyph-like stripes.
        au(scenes[-1][2],word,*([0x33333333]*(1024*512//16)))
    for left in [.001,.1,3.8,3.99]:
        add(f'toast-edge-{left}',atlas_edits=[(0x1f0000//4,(0x495a4e31,))],
            atlas_floats=[(0x1f0000//4+4,(left,))])
    for progress in [0.0,.005,.01,.5,1.0]:
        add(f'network-edge-{progress}',atlas_edits=[(grid,(0x495a4752,0,0,1)),(core+37289,(1,)),(pc,(0x314c4350,1))],
            atlas_floats=[(anim+41,(progress,))])
    for level in [0,15,100,356,999]:
        add(f'battery-{level}',atlas_edits=[(0xf0080//4+3,(level,))])
    add('overlapping-dialogs',[(884,(1,)),(880+15*4,(2,)),(92,(3,))])
    add('fade-to-black',state_floats=[(960,(.75,0.0))])
    add('picker-page',[(800,(1,5,0,0)),(840,(32,))],atlas_edits=[(grid,(0x495a4752,40,20)),(core+37290+60,(32,))])

selected=os.environ.get('IZ2_SHADER_TEST_SCENES')
if selected:
    names=set(selected.split(','));assert names<={s[0] for s in scenes},names
    scenes=[s for s in scenes if s[0] in names]
results=[]
env={**os.environ,'MESA_SHADER_CACHE_DISABLE':'true','__GL_SHADER_DISK_CACHE':'0'}
for name,s,a in scenes:
    (out/'state.bin').write_bytes(s);(out/'atlas.bin').write_bytes(a)
    pixels=[];timings=[]
    for mode in ['baseline','candidate']:
        proc=run([out/'render',out/'state.bin',out/'atlas.bin',out/mode,out/'frame.rgba','12','60'],env={**env,**({'HB_LAYER_COUNT':str(len(layers))} if layers and mode=='candidate' else {})})
        timings.append(json.loads(proc.stderr.decode().splitlines()[-1]))
        pixels.append(np.frombuffer((out/'frame.rgba').read_bytes(),dtype=np.uint8).copy())
    diff=np.abs(pixels[0].astype(np.int16)-pixels[1].astype(np.int16))
    row=dict(scene=name,maxDifference=int(diff.max()),differentChannels=int(np.count_nonzero(diff)),
             meanDifference=float(np.mean(diff)),baseline=timings[0],candidate=timings[1])
    results.append(row);print(json.dumps(row),flush=True)
    (out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    if name in ['catalog','search','install','network'] or name.startswith(('clock-','wave-')) or diff.max()>1:
        for mode, data in zip(['baseline','candidate'],pixels):
            Image.fromarray(data.reshape((1080,1920,4))).save(out/f'{name}-{mode}.png')
    if not layers:
        assert diff.max()<=1, f'{name}: changed rendering'
        assert np.count_nonzero(diff)<len(diff)*.0001, f'{name}: excessive rounding differences'
    else:
        assert diff.max()<=1, f'{name}: layered compositing mismatch'
        assert float(np.mean(diff))<0.25, f'{name}: excessive layered rounding'
for name in ['frame.rgba','state.bin','atlas.bin']:(out/name).unlink()
print(json.dumps({'passed':True,'scenes':len(results),'scope':'host Vulkan visual equivalence; no console performance claim'}))
