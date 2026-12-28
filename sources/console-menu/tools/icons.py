# Controller-scale 2x density masks on the 720p tools surface.
from PIL import Image, ImageDraw
import os
from pathlib import Path
canvas=Image.new("L",(120*9,120))
for i in range(9):
    d=ImageDraw.Draw(canvas)
    def pt(x,y):return (x+40*i)*3,y*3
    def line(*coords):d.line([pt(*p) for p in coords],fill=255,width=7,joint='curve')
    def rect(x,y,w,h,r):d.rounded_rectangle([pt(x,y),pt(x+w,y+h)],r*3,outline=255,width=7)
    def ring(x,y,r,fill=None):d.ellipse([pt(x-r,y-r),pt(x+r,y+r)],outline=255,width=7,fill=fill)
    if i==0:
        rect(4,11,32,22,4);line((4,16),(4,9),(7,6),(16,6),(21,11));line((10,18),(25,18))
    elif i==1:
        line((12,33),(12,7));line((4,15),(12,7),(20,15));line((28,7),(28,33));line((20,25),(28,33),(36,25))
    elif i==2:
        ring(20,20,16);d.ellipse((pt(13,4),pt(27,36)),outline=255,width=6);line((4,20),(36,20))
    elif i==3:
        rect(4,5,32,30,5);ring(14,15,3);line((6,30),(15,23),(20,27),(29,17),(36,24))
    elif i==4:
        rect(4,7,32,11,3);rect(4,23,32,11,3);ring(29,12.5,1.5,255);ring(29,28.5,1.5,255)
    elif i==5:
        d.arc((pt(5,5),pt(35,35)),120,352,fill=255,width=7);line((26,15),(35,18),(37,9));line((20,13),(20,31));line((12,24),(20,32),(28,24))
    elif i==6:
        rect(4,5,32,9,2);rect(7,13,26,22,3);line((15,21),(25,21))
    elif i==7:
        for r in (9,16,23):d.arc([pt(20-r,31-r),pt(20+r,31+r)],224,316,fill=255,width=8)
        ring(20,31,2,255)
    else:
        line((2,21),(10,21),(16,7),(23,33),(29,17),(32,21),(38,21))
with open(Path('build/tools/icons.h'),'w') as f:
    edge=int(os.getenv("IZ_TOOLS_HEIGHT","1080"))//18
    print(f"constexpr int iconEdge={edge};",file=f)
    print('static const unsigned char icons[]={',file=f)
    for i in range(9):
        img=canvas.crop((i*120,0,(i+1)*120,120)).resize((edge,edge),Image.Resampling.LANCZOS)
        print(','.join(map(str,img.tobytes()))+',',file=f)
    print('};',file=f)
