from PIL import Image,ImageFont,ImageDraw
from pathlib import Path
import sys, os
d=Path(sys.argv[1])
out=d/'glyphs.h'
height=int(os.getenv("IZ_TOOLS_HEIGHT","1080"))
assert height in (1080,2160)
scale=height/720
if (d/'tools.ui').exists() and out.exists() and out.stat().st_mtime>Path(__file__).stat().st_mtime and out.open().readline().strip()==f'#define IZ_TOOLS_HEIGHT {height}': quit()
chars=list(range(32,127))+list(range(1024,1120))+[183,8230,8212,8594,8592,8593,8595,10003]
raw=bytearray()
with out.open('w') as f:
    print(f'#define IZ_TOOLS_HEIGHT {height}',file=f)
    print('struct Glyph {int face,id,w,h,step,at,cx,cy;}; static const Glyph glyphs[]={',file=f)
    for face,(size,bold) in enumerate([(17,False),(21,True),(34,True),(15,True),(18,True)]):
        size=round(size*scale)
        font=ImageFont.truetype('/usr/share/fonts/TTF/DejaVuSans'+('Condensed' if face==4 else '')+('-Bold' if bold else '')+'.ttf',size)
        for c in chars:
            ch=chr(c)
            a=round(font.getlength(ch))
            img=Image.new('L',(a+6,size+round(10*scale)))
            ImageDraw.Draw(img).text((round(scale),round(scale)),ch,fill=255,font=font)
            x0,y0,x1,y1=img.getbbox() or (0,0,0,0)
            print('{%d,%d,%d,%d,%d,%d,%d,%d},'%(face,c,*img.size,a,len(raw),(x0+x1)//2,(y0+y1)//2),file=f)
            raw.extend(img.tobytes())
    (d/'tools.ui').write_bytes(raw)
    print('};',file=f)
    import zlib
    print(f'#define IZ_ALPHA_BYTES {len(raw)}u\n#define IZ_ALPHA_CRC {zlib.crc32(raw)}u',file=f)
    print('#ifndef IZ_EMBEDDED\nstatic const unsigned char alpha[]={',file=f)
    for i in range(0,len(raw),64): print(','.join(map(str,raw[i:i+64]))+',',file=f)
    print('};\n#endif',file=f)
