"""Check the BreRun artwork reader with ASan and UBSan."""
import struct
from pathlib import Path
from tempfile import TemporaryDirectory
import importlib.util
import json
import subprocess
import sys

sys.dont_write_bytecode = True
menu = Path(__file__).resolve().parents[3]
native = menu / "native-build/native"
baseline = Path(json.loads((menu / "local-links.json").read_text())["baseline-verified.nro"]).parent
spec = importlib.util.spec_from_file_location("catalog", baseline / "tests/catalog.py")
harness = importlib.util.module_from_spec(spec)
spec.loader.exec_module(harness)
harness.native = native

body = harness.main.split("int main(void)")[0] + r"""
unsigned char *stbi_load_from_memory(const unsigned char *a,int b,int *c,int *d,int *e,int f){
    (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;abort();
}
void stbi_image_free(void *p){(void)p;abort();}
bool installed_artwork(FILE *a,uint64_t b,bool c,uint32_t *d){(void)a;(void)b;(void)c;(void)d;abort();}
int main(int argc,char **argv){
    if(argc==1){
        assert(brerun_catalog_read(&shortcuts));
        unsigned hd=0,available=0;
        program_count=shortcuts.count;
        programs=calloc(BRERUN_LIMIT,sizeof *programs); assert(programs);
        uint32_t tile[106496/4]={0};
        for(unsigned i=0;i<program_count;i++){
            programs[i].shortcut=i+1;
            if(shortcuts.cards[i].available)available++;
            assert(iz_ounce_menu_icon(i+1,tile));
            if(tile[HD_META]==HD_TYPE)hd++;
            else assert(!tile[HD_META]);
        }
        printf("SD snapshot: %u HD, %u available, %u total\n",hd,available,program_count);
        free(programs); programs=NULL;
    }else{
        assert(argc==3);
        MenuCover original={0};
        FILE *file=fopen("thumb","rb");
        assert(file&&fread(original.data,1,sizeof original.data,file)==sizeof original.data);
        assert(!fclose(file));
        BrerunCard card={.title_id="0000000000000100"};
        for(int pass=0;pass<2;pass++){
            MenuCover image=original;
            bool ok=hd_game(&card,&image);
            assert(ok==!!atoi(argv[1]));
            if(ok)assert(image.type==HD_TYPE&&image.tint==strtoul(argv[2],NULL,16));
            else assert(!memcmp(&image,&original,sizeof image));
        }
    }
    hd_index_reset();
    return 0;
}
"""

with TemporaryDirectory() as tmp:
    home = Path(tmp)
    harness.compile_catalog(home, native / "apps.c", body, False)
    root = home / "sdmc:/switch/nx2-brerun/.library-cache"
    other = home / "sdmc:/iz2s/modules/nx2-brerun/.library-cache"
    for path in (root, other):
        path.mkdir(parents=True)

    def index(version=9, generation=1, keys=(14,)):
        result = struct.pack("<8sQQ", f"BRERIDX{version}".encode(), generation, len(keys))
        for key in keys:
            record = bytearray(784)
            struct.pack_into("<Q", record, 648, 256)
            struct.pack_into("<Q", record, 672, key)
            result += record
        return result

    def run(ok=True, tint="ff203644"):
        subprocess.run([home / "test", str(int(ok)), tint], cwd=home, check=True)

    def art(width, height):
        side = min(width, height)
        left, top = (width-side)//2, (height-side)//2
        pixels = b"".join(bytes(((x-left)%256, (y-top)%256, 32, 255))
                          for y in range(height) for x in range(width))
        (home / "thumb").write_bytes(b"".join(
            pixels[pos:pos+4] for y in range(96) for x in range(96)
            for pos in [4*((top+y*side//96)*width+left+x*side//96)]))
        return struct.pack("<8sQII", b"BRERART1", 14, width, height) + pixels

    first, second = root / "index.0", root / "index.1"
    cover = root / "000000000000000e.rgba"
    raw = art(256,256)
    cover.write_bytes(raw)
    for version in range(6,10):
        first.write_bytes(index(version))
        run()
    for invalid in (index(5), index()[:-1], index()+b"x", index(keys=(17,))):
        first.write_bytes(invalid)
        run(False)
    first.write_bytes(index(keys=(0,17,14)))
    second.write_bytes(index(generation=2)[:-2])
    run()
    second.write_bytes(index(generation=2, keys=()))
    run(False)
    second.unlink()
    for bad in (raw[:-1], raw+b"x", raw[:8]+bytes(8)+raw[16:],
                raw[:24]+bytes(4)+raw[28:], raw[:31]+bytes(1)+raw[32:]):
        cover.write_bytes(bad)
        run(False)
    for width, height in ((256,384),(379,256)):
        cover.write_bytes(art(width,height))
        run()
    cover.write_bytes(art(512,512))
    run(tint="ff206d89")
    first.rename(other / first.name)
    cover.rename(other / cover.name)
    run(tint="ff206d89")
    print("BreRun covers: index 6–9, duplicate IDs, crop, resampling and fallback passed")
    if len(sys.argv)==2:
        subprocess.run([home / "test"], cwd=sys.argv[1], check=True)
