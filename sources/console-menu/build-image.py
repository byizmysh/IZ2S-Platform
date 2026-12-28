from pathlib import Path
import struct,zlib,hashlib,json
root=Path(__file__).resolve().parent
base=Path('/home/k2/Antigravity/MyLoveSwitch/releases/IZ2S-0.5.0-full-local/work/source/engines/iz2s-core/runtime/package/iz2s/izlauncher.iza')
old=base.read_bytes();data=bytearray(old[:512]);changed={3:(root/'build/app.frag.spv').read_bytes(),4:(root/'build/app.comp.spv').read_bytes()}
for i in range(12):
 off,size,crc,res=struct.unpack_from('<4I',old,176+i*16)
 if not size:continue
 blob=changed.get(i,old[off:off+size]);assert zlib.crc32(old[off:off+size])==crc
 data.extend(b'\0'*(-len(data)%16));start=len(data);data.extend(blob)
 struct.pack_into('<4I',data,176+i*16,start,len(blob),zlib.crc32(blob),res)
struct.pack_into('<I',data,16,len(data))
p=root/'base/engines/iz2s-core/runtime/package/iz2s/izlauncher.iza'
if p.is_symlink():p.unlink()
p.write_bytes(data)
print(json.dumps(dict(bytes=len(data),sha256=hashlib.sha256(data).hexdigest(),changedSections=[3,4])))
