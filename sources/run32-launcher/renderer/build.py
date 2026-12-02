#!/usr/bin/env python3
"""Compile independent menu layers from the canonical scene, without forking UI.

Each layer represents C' = rgb + C * transmission. Fixed-function blending
composes these affine operations in the original order. Input compute, ABI and
application rendering are not transformed. Generated files are build products.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

LAYERS = [
    ('background', 'col=vec4(focusBackground(p),0.0);'),
    ('content', '''if(iz2ContentHit(p)){
      float scroll=clamp(uintBitsToFloat(c.rows[13]),0.0,iz2ScrollMax());
      col=iz2Content(p+vec2(0,scroll),col);
      col=mix(vec4(0,0,0,1),col,smoothstep(IZ2_CONTENT_TOP,IZ2_CONTENT_TOP+18.0,p.y)*(1.0-smoothstep(IZ2_CONTENT_BOTTOM-20.0,IZ2_CONTENT_BOTTOM,p.y)));
    }'''),
    ('header', '''vec2 header=p+vec2(0,FOCUS_HEADER_RISE);
      menuHeader(header,col);focusHeader(header,col);iz2ClockDraw(header,col);iz2BatteryDraw(header,col);'''),
    ('footer', '''loadProgressDraw(p,col,vec2(80,835),vec2(730,128));
      if(!iz2NetworkAvailable())col=menuSourceHint(p,col,vec2(850,996),.7);
      menuFooter(p,col);iz2AuthorCredit(p,col);'''),
    ('connections', 'if(iz2NetworkAvailable())iz2Connections(p,col);'),
    ('search', 'if(c.rows[1]!=0u)col=focusSearchDraw(p,col);'),
    ('removal', 'col=menuRemovalDraw(p,col,1008.0);'),
    ('install', 'col=menuInstallDraw(p,col);'),
    ('preview', 'col=nroPreviewDraw(p,col);'),
    ('error', 'col=menuLaunchErrorDraw(p,col);'),
    ('toast', 'col=notification(p,col);'),
    ('status', 'if(!iz2NetworkAvailable())col=rsDraw(p,col,vec2(1090,1008));'),
    ('transition', 'col=iz2LaunchTransition(p,col);'),
]

# Conservative scissors and GPU-side visibility. Each layer uses one oversized
# triangle: no internal diagonal edge during alpha-blended launch animations.
# The scissor preserves the old pixel bounds without a second triangle.
PLAN = {
    'background': ('true', '0,0,1920,1080'),
    'content': ('true', '0,IZ2_CONTENT_TOP,1920,IZ2_CONTENT_BOTTOM'),
    'header': ('true', '0,12,1920,96'),
    'footer': ('true', '0,832,1920,1042'),
    'connections': ('iz2NetworkAvailable()&&rsInlineAllowed()&&!loadProgressVisible()', '0,0,1920,1080'),
    'search': ('c.rows[1]!=0u', '0,0,1920,1080'),
    'removal': ('c.rows[15]!=0u||c.rows[16]!=0u||c.rows[18]!=0u', '0,0,1920,1080'),
    'install': ('c.piece.x!=0&&c.game.x!=0u', '0,0,1920,1080'),
    'preview': ('c.rows[14]>0u&&c.rows[14]<=min(c.library.x,15u)&&nroPreviewTile(nroPreviewBase(c.rows[14]-1u))', '0,0,1920,1080'),
    'error': ('c.state.w!=0u', '0,0,1920,1080'),
    'toast': ('c.atlas[TOAST]==0x495a4e31u&&uintBitsToFloat(c.atlas[TOAST+4u])>0.0', '1344,847,1864,1002'),
    'status': ('!iz2NetworkAvailable()&&rsInlineAllowed()&&!loadProgressVisible()', '0,934,1920,1030'),
    'transition': ('c.transition.x>0.0', '0,0,1920,1080'),
}

def run(args):
    return subprocess.run(list(map(str, args)), check=True, capture_output=True, text=True).stdout

def scissor_bounds(bounds, source):
    values=[]
    for token in bounds.split(','):
        if not token.isdigit():
            match=re.search(r'\b'+re.escape(token)+r'\s*=\s*(\d+(?:\.\d+)?)\s*[,;]', source)
            if not match:
                raise ValueError('Non-constant layer bound: '+token)
            token=match[1]
        number=float(token)
        if not number.is_integer():
            raise ValueError('Non-integral layer bound: '+token)
        values.append(int(number))
    x,y,right,bottom=values
    if not (0<=x<right<=1920 and 0<=y<bottom<=1080):
        raise ValueError('Layer bounds outside the viewport')
    return [x,y,right-x,bottom-y]

def remove_function(source, name):
    match=re.search(r'\b(?:vec3|void)\s+'+name+r'\([^)]*\)\s*\{',source)
    if not match:
        raise ValueError(f'Missing scene function {name}')
    end=match.end(); depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}'); end+=1
    return source[:match.start()]+source[end:]

def scene(source):
    source=remove_function(remove_function(source,'main'),'iz2MenuDraw')
    # Only color-carrying draw functions become affine operations. Pure color,
    # icon, coverage, geometry and font functions stay byte-for-byte unchanged.
    signature=re.compile(r'\b(vec3|void)\s+(\w+)\(([^()]*(?:inout )?vec3 col[^()]*)\)')
    source=signature.sub(lambda m:('vec4' if m[1]=='vec3' else 'void')+' '+m[2]+'('+m[3].replace('vec3 col','vec4 col')+')',source)
    source=re.sub(r'col\s*\+=([^;]+);',r'col+=vec4(\1,0.0);',source)
    # Keep one card call site: selected cards are still drawn last. This avoids
    # cloning the entire artwork and typography program during inlining.
    begin=source.index(' for (int i = - 1; i <= 7; i ++) {',source.index('vec4 iz2Content('))
    end=source.index('\n if (empty)',begin)
    source=source[:begin]+''' for(int i=-1;i<=8;i++){
      bool selected=i==8;
      vec2 center=selectedCenter;
      uint actual=chosen,b=base;
      if(selected){if(!selectedVisible)continue;}
      else{
        int index=first+i;if(index<0||index>=int(realCount))continue;
        center=focusCardCenter(float(index));if(!focusCardVisible(center))continue;
        actual=localPicker?uint(index):focusIndex(uint(index));b=slotBase(picker?16u+actual:actual);
        if(!add&&actual==chosen){selectedVisible=true;selectedCenter=center;continue;}
      }
      bool marked=picker&&(c.bagMeta.z&(1u<<actual))!=0u;
      col=iz2Card(p,col,b,actual,center,selected,marked,localPicker);
    }'''+source[end:]
    pos=source.index('layout(location')
    source=source[:pos]+'''// rgb: emitted premultiplied color; a: remaining background transmission.
vec4 mix(vec4 previous,vec3 color,float coverage){
    return vec4(mix(previous.rgb,color,coverage),previous.a*(1.0-coverage));
}
'''+source[pos:]
    return source

def build(output, header=None, base=None):
    output.mkdir(parents=True,exist_ok=True)
    shaders=(base/'sources/run32-launcher/shaders') if base else Path(__file__).resolve().parent.parent/'shaders'
    text=scene(run(['glslangValidator','-E','-DIZ_CORE_LOCAL_ADD',shaders/'app.frag']))
    manifest=[]
    for index,(name,body) in enumerate(LAYERS):
        path=output/f'{index:02}-{name}.frag'
        path.write_text(text+'\nvoid main(){vec2 p=gl_FragCoord.xy;vec4 col=vec4(0,0,0,1);\n'+body+'\noutColor=vec4(col.rgb,1.0-col.a);}\n')
        run(['glslangValidator','-V','-Os',path,'-o',str(path)+'.spv'])
        run(['spirv-val',str(path)+'.spv'])
        data=Path(str(path)+'.spv').read_bytes()
        active,bounds=PLAN[name]
        scissor=scissor_bounds(bounds,text)
        vertex=output/f'{index:02}-{name}.vert'
        vertex.write_text(remove_function(text,'focusBackground')+f'''
void main(){{
  if(!({active})){{gl_Position=vec4(0,0,0,1);return;}}
  vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
  gl_Position=vec4(p*2.0-1.0,0,1);
}}
''')
        run(['glslangValidator','-V','-Os',vertex,'-o',str(vertex)+'.spv'])
        run(['spirv-val',str(vertex)+'.spv'])
        vdata=Path(str(vertex)+'.spv').read_bytes()
        manifest.append(dict(name=name,file=path.name+'.spv',bytes=len(data),sha256=hashlib.sha256(data).hexdigest(),
                             vertex=vertex.name+'.spv',vertexBytes=len(vdata),vertexSha256=hashlib.sha256(vdata).hexdigest(),vertices=3,scissor=scissor))
    (output/'layers.json').write_text(json.dumps(manifest,indent=2)+'\n')
    if header:
        root=shaders.parents[2]
        image=(root/'engines/iz2s-core/runtime/package/iz2s/izlauncher.iza').read_bytes()
        # Refuse to bind these scene sources to a different menu payload.
        canonical=output/'canonical.frag.spv'
        run(['glslangValidator','-V','-Os','-DIZ_CORE_LOCAL_ADD',shaders/'app.frag','-o',canonical])
        offset,size=struct.unpack_from('<II',image,176+3*16)
        if canonical.read_bytes()!=image[offset:offset+size]:
            raise ValueError('Canonical menu source does not match packaged IZA')
        parts=[hashlib.sha256(image).digest()]
        lines=['/* Generated by renderer/build.py; never edit. */',
               '#define IZ2_RENDER_LAYERS '+str(len(manifest)),
               'typedef struct {const unsigned *code; unsigned bytes;} Iz2LayerCode;']
        entries=[]
        for i,row in enumerate(manifest):
            names=[]
            for role,key in [('vert','vertex'),('frag','file')]:
                blob=(output/row[key]).read_bytes();parts.append(hashlib.sha256(blob).digest())
                name=f'iz2_layer_{i}_{role}';names.append(name)
                words=struct.unpack('<'+'I'*(len(blob)//4),blob)
                lines.append('static const unsigned '+name+'[]={\n'+
                             '\n'.join(','.join(f'0x{x:08x}' for x in words[j:j+12])+',' for j in range(0,len(words),12))+'\n};')
            entries.append('{{'+names[0]+',sizeof '+names[0]+'},{'+names[1]+',sizeof '+names[1]+'}}')
        lines.append('static const Iz2LayerCode iz2_layer_code[IZ2_RENDER_LAYERS][2]={'+','.join(entries)+'};')
        lines.append('static const char *const iz2_layer_names[IZ2_RENDER_LAYERS]={'+','.join(json.dumps(r['name']) for r in manifest)+'};')
        lines.append('static const unsigned iz2_layer_scissors[IZ2_RENDER_LAYERS][4]={'+','.join('{'+','.join(map(str,r['scissor']))+'}' for r in manifest)+'};')
        recipe=json.dumps([{'vertices':r['vertices'],'scissor':r['scissor']} for r in manifest],separators=(',',':')).encode()
        for name,value in [('image_digest',parts[0]),('cache_key',hashlib.sha256(b'IZ2S layers v2\0'+b''.join(parts)+recipe).digest())]:
            lines.append('static const unsigned char iz2_layer_'+name+'[32]={'+','.join(str(x) for x in value)+'};')
        lines.append('#define IZ2_LAYER_IMAGE_BYTES '+str(len(image)))
        header.write_text('\n'.join(lines)+'\n')
    return manifest

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--header',type=Path)
    args=parser.parse_args()
    print(json.dumps(build(args.output,args.header)))
