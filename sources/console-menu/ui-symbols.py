"""Vector controller prompts and UI symbols, baked alongside the text."""
import cairo, math
from PIL import Image,ImageDraw,ImageFont
from functools import lru_cache

keys={'hideaction':('A','Hide'),'removeaction':('A','Remove'),'cancel':('B','Cancel'),'play':('A','Play'),'open':('A','Open'),'manage':('Y','Settings'),
 'search':('-','Search'),'clear':('B','Clear search'),'add':('X','Add'),
 'managegroup':('X','Manage'),'savehint':('ZL','Recent'),'rebuild':('Y','Rebuild index'),
 'keyx':('X',''),'keya':('A',''),
 'options':('L3','Settings'),'back':('B','Back'),
 'select':('A','Select'),'start':('A','Open pair'),'apply':('A','Restore'),
 'batch':('ZR','Next batch'),'close':('B','Close'),'install':('A','Install'),
 'brplay':('A','BreRun'),'ftptip':('L + R3','Toggle FTP'),'tab':('L / R',''),
 'toggleon':('A','Start FTP'),'toggleoff':('A','Stop FTP'),
 'mtpon':('Y','Start MTP'),'mtpoff':('Y','Stop MTP'),'mtpback':('B','Stop MTP'),'mtpretry':('Y','Retry MTP'),
 'done':('B','Done'),'accept':('A','Confirm'),'swap':('← →','Change'),
 'nav':('↑ ↓','Navigate')}
symbols={'game':'pad','app':'apps','starred':'favorite','navall':'all','navpad':'pad','navapps':'apps','signal':'wifi',
 'bigsignal':'wifi','star':'solid','ftpmark':'ftp','viewicon':'view','palette':'palette',
 'usbmark':'usb','books':'books','dual':'dual','gear':'gear','lens':'lens'}
hi=set('credit github all favorites games apps brand version play open manage game app starred s1 s2 br nro iza search clear add options back select start settings network appearance library multi system style accent bg motion theme classic mountains strip grid list on off ip search tab ftptip done toggleon toggleoff'.split())|set(symbols)
@lru_cache(None)
def font(pt,bold=False):
 return ImageFont.truetype('base/language/fonts/DejaVuSans'+('-Bold' if bold else '')+'.ttf',pt)
def vector(key):
 s=cairo.ImageSurface(cairo.FORMAT_A8,40,40);g=cairo.Context(s)
 g.set_line_cap(cairo.LINE_CAP_ROUND);g.set_line_join(cairo.LINE_JOIN_ROUND);g.set_line_width(2.6)
 def path(*coords):
  g.move_to(*coords[0])
  for pts in coords[1:]:
   if len(pts)==6:g.curve_to(*pts)
   else:g.line_to(*pts)
  g.stroke()
 def circle(x,y,r,fill=False):
  g.arc(x,y,r,0,2*math.pi)
  if fill:g.fill()
  else:g.stroke()
 def box(x,y,w,h,r):
  for i,(u,v) in enumerate([(x+w-r,y+r),(x+w-r,y+h-r),(x+r,y+h-r),(x+r,y+r)]):
   g.arc(u,v,r,(i-1)*math.pi/2,i*math.pi/2)
  g.close_path();g.stroke()
 if key=='all':
  for x in [11,29]:
   for y in [11,29]:circle(x,y,5.6,True)
 elif key in ('view','apps'):
  for x in [5,23]:
   for y in [5,23]:box(x,y,12,12,3)
 elif key=='books':
  box(4,6,7,28,1);box(14,6,7,28,1);path((25,7),(30,5),(37,32),(31,34),(25,7))
 elif key=='palette':
  path((22,36),(5,38,0,17,10,9),(26,-5,47,19,30,23),(24,24,19,23,23,30),(25,33,25,35,22,36))
  for x,y in [(11,19),(16,12),(25,12),(29,17)]:circle(x,y,1.7,True)
 elif key=='pad':
  path((20,9),(28,9),(34,9,35,14,37,26),(38,34,32,34,25,26),(15,26),(8,34,2,34,3,26),(5,14,6,9,12,9),(20,9))
  path((10,18),(18,18));path((14,14),(14,22));circle(26,20,1.5,True);circle(30,16,1.5,True)
 elif key in ('favorite','solid'):
  # Keep the cap and tip optically centered after rotating the pin.
  g.translate(19.2,20.55);g.rotate(math.radians(56))
  g.set_line_width(2.15)
  g.move_to(-6.3,-14.5);g.line_to(6.3,-14.5)
  g.curve_to(8.7,-14.5,8.7,-11,6.6,-10.7)
  g.line_to(4.5,-10.4);g.line_to(4.5,-3.6)
  g.curve_to(4.5,-.4,9.3,-.4,9.3,4.)
  g.curve_to(9.3,4.7,8.9,5.,8.1,5.)
  g.line_to(-8.1,5.);g.curve_to(-8.9,5.,-9.3,4.7,-9.3,4.)
  g.curve_to(-9.3,-.4,-4.5,-.4,-4.5,-3.6)
  g.line_to(-4.5,-10.4);g.line_to(-6.6,-10.7)
  g.curve_to(-8.7,-11,-8.7,-14.5,-6.3,-14.5);g.close_path()
  if key=='solid':g.fill()
  else:g.stroke()
  g.move_to(-1.45,4.4);g.line_to(1.45,4.4);g.line_to(.55,15.)
  g.line_to(0,17.);g.line_to(-.55,15.);g.close_path();g.fill()
 elif key=='wifi':
  for r in (10,17,24):
   g.arc(20,33,r,-2.36,-.78);g.stroke()
  circle(20,32,2.4,True)
 elif key=='ftp':
  path((9,33),(9,6),(3,12));path((9,6),(15,12));path((29,6),(29,33),(23,27));path((29,33),(35,27))
 elif key=='usb':
  path((20,33),(20,6));path((15,9),(20,3),(25,9))
  path((20,28),(9,22),(9,17));circle(9,15,3.5,True)
  path((20,23),(31,17),(31,14));g.rectangle(27.5,8,7,7);g.fill()
  circle(20,33,4,True)
 elif key=='dual':
  box(3,7,34,26,4);path((20,8),(20,32))
 elif key=='gear':
  circle(20,20,11.5);circle(20,20,4.5)
  for i in range(8):
   t=math.pi*i/4;path((20+12*math.cos(t),20+12*math.sin(t)),(20+16*math.cos(t),20+16*math.sin(t)))
 elif key=='lens':
  circle(17,17,12);path((26,26),(35,35))
 s.flush()
 return Image.frombytes('L',(40,40),bytes(s.get_data()))
def controller_key(button,w,rect):
 # Position by the visible ink, including ascenders and asymmetric bearings.
 glyph=Image.new('L',(256,160))
 face=font(84 if rect else 90)
 ImageDraw.Draw(glyph).text((128,80),'−' if button=='-' else button,font=face,anchor='mm',fill=255)
 glyph=glyph.crop(glyph.getbbox())
 cap=Image.new('L',(w*4,160))
 cap.paste(glyph,((cap.width-glyph.width+1)//2,(cap.height-glyph.height+1)//2))
 if button not in ('+','/'):
  ImageDraw.Draw(cap).rounded_rectangle((4,12,4*w-5,147),radius=29 if rect else 68,width=9,outline=255)
 return cap.resize((w,40),Image.Resampling.LANCZOS)
def key_width(button):
 if button in ('+','/'):return 20
 if button in ('L3','R3','ZR','ZL'):return 54
 return 48 if button in ('L','R') else 36
def key_end(key):
 return 2+sum(key_width(b)+4 for b in keys[key][0].split())-4
def mask(key,title):
 im=Image.new('L',(1024,40));draw=ImageDraw.Draw(im);x=2
 if key.startswith('list_') or key in ('format','where','path','modules','via'):
  face=font(24,True)
  draw.text((2,28),title,font=face,anchor='ls',fill=255)
  return im,math.ceil(face.getlength(title))+4
 if key in symbols:
  im.paste(vector(symbols[key]),(0,0));x=40
  if key not in ('game','app','starred'):return im,40
  x+=10
 if key in keys:
  combo,title=keys[key]
  for button in combo.split():
   w=key_width(button)
   im.paste(controller_key(button,w,w>=48),(x,0));x+=w+4
  x=key_end(key)
  if not title:return im,x+2
  # Compact bold prompts on a common baseline. Compress only the text,
  # never the controller symbols. Rasterize at 4x for subpixel spacing.
  face=font(27*4,True)
  full=math.ceil(face.getlength(title))+8
  text=Image.new('L',(full,160))
  ImageDraw.Draw(text).text((4,120),title,font=face,anchor='ls',fill=255)
  width=round(full*.9/4)
  im.paste(text.resize((width,40),Image.Resampling.LANCZOS),(x+8,0))
  return im,x+width+10
 if key=='starred':title='Favorite'
 if key in ('credit','github'):
  # Use the footer baseline at native resolution. Preserve an exact advance
  # between the regular prefix and the bold author name.
  for part in title.split(' '):
   face=font(24,part=='IZMYSH')
   draw.text((x,29),part,font=face,anchor='ls',fill=255)
   x+=round(face.getlength(part))+8
  return im,x-8+2
 if key=='brand':
  for ch in title:
   draw.text((x,33),ch,font=font(35,True),anchor='ls',fill=255)
   x+=int(font(35,True).getlength(ch))-2
  return im,x+5
 face=font(28,key in ('settings','addtitle','ftptitle','mtptitle','dialogtitle','find','shortcuttitle'))
 draw.text((x,30),title,font=face,anchor='ls',fill=255)
 return im,int(x+face.getlength(title))+3
