"""One bounded coverage atlas for console-sized labels. Offsets are in words."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import struct
from alpine import ridges
strings = """all All
favorites Favorites
games Games
apps Apps
brand IZ2S
version 0.7.0
play A   Play
open A   Open
manage Y   Settings
game Game
app Application
star Pin
starred Favorite
s1 Switch 1   /   NX2 BreRun
s2 Switch 2   /   NX2 BreRun
br NX2 BreRun
nro NRO
iza IZA
search −   Search
clear B   Clear search
add X   Add
options L3   Settings
back B   Back
select A   Select
none No results
empty Your library is empty
nofav No favorites yet
favtip Press Y on an app to add it to Favorites.
emptytip Press X to add an application.
reset Clear the search or choose another tab.
first Choose the first app
second Choose the second app
ready Choose a layout
left Left
right Right
split Split
float Float
duplicate Already selected
blocked Full screen only
blockedgame Game shortcuts open in full screen
supported Available for Split
start A   Open pair
settings Settings
network Connection
appearance Appearance
library Library
multi Split
system System
ip Local network
style View
accent Accent
bg Background
motion Motion
strip Ribbon
grid Grid
list List
lime Lime
blue Sky
purple Violet
art Artwork
wave Wave
solid Solid
on On
off Off
sort Order
stars Favorites first
az Name
folder Folder
restore Show hidden shortcuts
apply A   Restore
layout Default layout
focus Input
sound Audio
mute Muted
about IZ2S 0.7.0   /   KaiHEN
credit Created by IZMYSH ·
github GitHub @byizmysh
recent Recent activity
error Could not save changes
ok Shortcuts restored
tab L / R
where Location
path SD / switch
modules SD / iz2s / modules
via Provider
format Format
missing Unavailable
refresh Refresh in BreRun
saved Favorite
addtitle Add an application
sd Choose from SD card
ftp Transfer via FTP
layer LayeredFS apps require full screen
install A   Install
installed Installed
collection SD packages
batch ZR   Next batch
brplay A   BreRun
sdempty No packages found
theme Theme
classic Classic
mountains Mountains
navall All
navpad Games
navapps Apps
signal Signal
ftpmark FTP
viewicon View
palette Color
books Library
dual Split
gear System
lens Search
toggleon Start FTP
toggleoff Stop FTP
done Done
nav Navigate
swap Change
ftptitle FTP
mtptitle MTP
usbmark USB
usbline USB cable
mtpon Start MTP
mtpoff Stop MTP
mtpback Stop MTP
mtpretry Retry MTP
mtplock Transferring…
wait Waiting
fail Error
dash —
find Find an app
type Search
spacebar Space
erase ←
wipe Clear
finish Done
hideaction Hide
removeaction Remove
cancel Cancel
ftpactive Running
ftpidle Stopped
ftpnone Unavailable
ftpstart Connect over Wi-Fi or LAN.
ftpretry Check Wi-Fi or LAN and retry.
ftpwait Waiting for IP…
ftpcause Stop MTP to use FTP.
ftpreq No network access.
recentempty Open an app to see it here.
dialogtitle App settings
shortcuttitle Game shortcut
savehint ZL   Recent
rename Name
rebuild Y   Rebuild index
failed Could not save changes
managegroup X   Manage
keyx X
keya A
splitruntime Split unavailable
splitreason NRO runtime error E606
splithelp Use full screen for this app.
startup On startup
chooser DualBoot
stockmenu KaiHEN
sdcard SD card
lightmode Light mode
simpleview Simple view
tools Tools
"""
labels=[s.split(' ',1) for s in strings.strip().splitlines()]
# List shares wording with the rest of the menu, but not its display weight.
list_keys={'split','saved','nro','iza','blocked','supported','on','off'}
labels += [('list_'+k,v) for k,v in labels if k in list_keys]
labels.extend((f'chr{code}',chr(code)) for code in range(32,127))
assert len(set(i for i,_ in labels))==len(labels)
data=bytearray(8*len(labels))
gl=[]
widths={}
exec(Path("ui-symbols.py").read_text())
for i,(key,label) in enumerate(labels):
    gl.append(f'const uint U_{key.upper()}={i}u;')
    pic,width=mask(key,label)
    widths[key]=width
    assert width<=1024,(key,width)
    top,bottom=(pic.getbbox() or (0,0,1,1))[1::2]
    bits=4 if key in hi or key in keys or key.startswith('chr') and label.isdigit() else 2
    if key in {"managegroup","savehint","rebuild","keyx","keya"}:bits=2
    step=32//bits
    stride=(width+step-1)//step*step
    meta=width|(top<<12)|((bottom-top)<<18)|((bits==4)<<24)
    # Upper seven bits store the end of each prompt in two-pixel units.
    if key in keys:
        cap_end=key_end(key)
        assert 0<cap_end<=254
        meta|=(cap_end//2)<<25
    struct.pack_into('<II',data,i*8,len(data)//4,meta)
    raw=pic.crop((0,top,stride,bottom)).tobytes()
    by=8//bits
    unit=255//((1<<bits)-1)
    data.extend(sum(((raw[j+k]+unit//2)//unit)<<(bits*k) for k in range(by)) for j in range(0,len(raw),by))
# Bake label edges once for both the visible commands and touch targets.
def footer(key,x):
    end=x+widths[key]
    gl.append(f'const vec2 FOOT_{key.upper()}=vec2({x}.,{end}.);')
    return end+36
x=68
for key in ('add','options'):x=footer(key,x)
for key in ('search','clear'):footer(key,x)
x=footer('back',68)
for key in ('select','start','install'):footer(key,x)
gl.append('const float FOOT_Y=1014.;')
assert len(data)%4==0
gl.append(f'const uint U_RIDGES={0x121000//4+len(data)//4}u;')
data.extend(b''.join(ridges()))
assert len(data)<=0x4f000, len(data)
Path('build/library.bin').write_bytes(data)
Path('base/sources/run32-launcher/shaders/library-labels.glsl').write_text('\n'.join(gl)+f'\nconst uint U_COUNT={len(labels)}u;\n')
Path('native-build/native/library-labels.h').write_text('#pragma once\nstatic const unsigned char library_labels[]={\n'+'\n'.join(','.join(map(str,data[i:i+48]))+',' for i in range(0,len(data),48))+'\n};\n')
print('Labels',len(data))
