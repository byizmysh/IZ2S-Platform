"""Compare real catalog output and I/O counts, with normal/unknown dirent types.

Optional argv[1] is the previous apps.c to run the same fixtures against.
Uses the shipped NRO validator, not a mock accepting every file.
"""
from pathlib import Path
import json, os, re, struct, subprocess, sys, tempfile

root = Path(__file__).resolve().parents[4]
native = root / 'sources/run32-launcher/native'
validator = root / 'sources/native-cheese/source/basic-launcher'
abi = root / 'engines/iz2s-core/source/izlauncher/legacy/native/abi.h'

instrument = r'''
static unsigned reads, seeks, stats, descriptor_stats, force_unknown;
static size_t counted_read(void *p,size_t a,size_t b,FILE *f){++reads;return fread(p,a,b,f);}
static __attribute__((unused)) int counted_seek(FILE *f,long p,int w){++seeks;return fseek(f,p,w);}
static int counted_stat(const char *p,struct stat *s){++stats;return lstat(p,s);}
static int counted_fstat(int fd,struct stat *s){++descriptor_stats;return fstat(fd,s);}
static struct dirent *counted_dir(DIR *d){struct dirent *e=readdir(d);if(e&&force_unknown)e->d_type=DT_UNKNOWN;return e;}
#define fread counted_read
#define fseek counted_seek
#define lstat counted_stat
#define fstat counted_fstat
#define readdir counted_dir
'''
main = r'''
#undef fread
#undef fseek
#undef lstat
#undef fstat
#undef readdir
#include <assert.h>
int main(void){
 force_unknown=getenv("UNKNOWN_TYPES")!=NULL;
 iz_ounce_apps_init(NULL);
 IzPlatformApp list[IZ_MAX_APPS];u32 count=0,total=0;
 assert(!iz_ounce_apps_page(list,IZ_MAX_APPS,0,&count,&total));
 assert(total==5&&count==total);
 unsigned r=reads,s=seeks,l=stats,f=descriptor_stats;
#ifdef __SWITCH2__
 assert(!sdk_live);
 printf("SDK {\"opens\":%u,\"sizes\":%u,\"reads\":%u,\"types\":%u,\"closes\":%u,\"requestedBytes\":%llu}\n",sdk_opens,sdk_sizes,sdk_reads,sdk_types,sdk_closes,(unsigned long long)sdk_bytes);
 unsigned sdk_before=sdk_calls;
#endif
 for(unsigned i=0;i<count;++i){
  char version[16]={0};iz_ounce_apps_version(list[i].token,version);
  printf("APP %s|%s|%s\n",list[i].id,list[i].name,version);
  IzOunceLaunch launch;assert(!iz_ounce_apps_prepare(list[i].token,&launch));
 }
 reads=seeks=stats=descriptor_stats=0;
 for(unsigned n=0;n<100;n++)assert(!iz_ounce_apps_page(list,IZ_MAX_APPS,0,&count,&total));
 assert(!reads&&!seeks&&!stats&&!descriptor_stats); /* no polling SD */
#ifdef __SWITCH2__
 assert(sdk_before==sdk_calls&&!sdk_live);
#endif
 IzOunceLaunch launch;assert(!iz_ounce_apps_prepare(list[0].token,&launch));
 FILE *file=fopen(launch.path,"r+b");assert(file&&!fseek(file,16,SEEK_SET));
 assert(fwrite("BAD!",1,4,file)==4&&!fclose(file));
 assert(iz_ounce_apps_prepare(list[0].token,&launch)==0xe85c);
 iz_ounce_apps_sd_changed(launch.path,false);
 iz_ounce_apps_invalidate();assert(!iz_ounce_apps_page(list,IZ_MAX_APPS,0,&count,&total));
 assert(total==4);
 iz_ounce_apps_init(NULL);
 printf("IO {\"reads\":%u,\"seeks\":%u,\"pathStats\":%u,\"descriptorStats\":%u}\n",r,s,l,f);
}
'''

def fixture(home):
    def nro(path, name, language=0, size=0x4000):
        header=bytearray(4096+56+size)
        struct.pack_into('<I',header,4,128);header[16:20]=b'NRO0'
        struct.pack_into('<I',header,24,4096)
        struct.pack_into('<6I',header,32,0,4096,4096,0,4096,0)
        header[4096:4100]=b'ASET';struct.pack_into('<QQ',header,4096+24,56,size)
        text=name.encode()+b'\0';offset=4096+56+language*0x300
        header[offset:offset+len(text)]=text
        if size>=0x3070:header[4096+56+0x3060:4096+56+0x3066]=b'1.2.3\0'
        p=home/path;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(header)
    nro('sdmc:/switch/a/first.nro','First')
    nro('sdmc:/switch/b/last.NRO','Последний',15)
    nro('sdmc:/switch/short.nro','Short',0,0x300)
    nro('sdmc:/iz2s/modules/nx2-brerun/nx2-brerun.nro','NX2')
    nro('sdmc:/iz2s/modules/module/launcher.nro','Module')
    nro('sdmc:/switch/.hidden.nro','Hidden')
    (home/'sdmc:/switch/broken.nro').write_bytes(b'NRO0')
    (home/'sdmc:/switch/a/not-a-program.txt').write_text('ignored')
    (home/'sdmc:/switch/symlink.nro').symlink_to('a/first.nro')
    (home/'sdmc:/switch/linkdir').symlink_to('b',target_is_directory=True)
    (home/'sdmc:/iz2s/modules/empty').mkdir()

def run(source, sdk=False):
    with tempfile.TemporaryDirectory(prefix='iz2s-catalog-test-') as name:
        home=Path(name)
        # Only the catalog's public scalar/record types are needed on the host;
        # keep their exact declarations from ABI instead of pulling GPU/SDK owners.
        declarations=['#include <stdbool.h>','#include <stdint.h>','#include <stddef.h>']
        for line in abi.read_text().splitlines():
            if re.match(r'typedef uint(?:8|32|64)_t |#define IZ_MAX_(?:APPS|PROGRAMS) |typedef .* IzPlatformApp;',line):
                declarations.append(line)
        header=(native/'apps.h').read_text().replace('#pragma once','').replace(
            '#include "../legacy/native/abi.h"','\n'.join(declarations))
        code=source.read_text().replace('#include "apps.h"',header)
        code=code.replace('#include "../../basic-launcher/nro-format.h"',
                          '#include "'+str(validator/'nro-format.h')+'"')
        if '#include "catalog-file.h"' in code:
            code=code.replace('#include "catalog-file.h"',instrument+'\n#include "catalog-file.h"',1)
        else:
            code=code.replace('typedef struct {IzPlatformApp',instrument+'\ntypedef struct {IzPlatformApp',1)
        (home/'test.c').write_text(code+main)
        if sdk:
            (home/'switch.h').write_bytes((Path(__file__).parent/'stub/catalog-switch.h').read_bytes())
        subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror',
                        '-Wno-misleading-indentation','-ffunction-sections','-fdata-sections',
                        '-fsanitize=address,undefined','-Wl,--gc-sections','-I'+str(native),
                        *(['-D__SWITCH2__','-I'+str(home)] if sdk else []),
                        str(home/'test.c'),str(validator/'nro-format.c'),'-o',str(home/'test')],check=True)
        results=[]
        for unknown in (False,True):
            case=home/str(unknown);case.mkdir();fixture(case)
            env=dict(os.environ)
            if unknown:env['UNKNOWN_TYPES']='1'
            result=subprocess.run([home/'test'],cwd=case,env=env,check=True,text=True,capture_output=True)
            lines=result.stdout.splitlines()
            results.append({'unknownTypes':unknown,'catalog':[line for line in lines if line.startswith('APP ')],'io':json.loads(lines[-1][3:]),
                            **({'sdk':json.loads(lines[0][4:])} if sdk else {})})
        assert results[0]['catalog']==results[1]['catalog']
        return results

if __name__=='__main__':
    current=run(native/'apps.c')
    sdk=run(native/'apps.c',True)
    for a,b in zip(current,sdk):assert a['catalog']==b['catalog']
    report={'passed':True,'current':current,'sdk':sdk,'scope':'host fixtures and SDK shim, not console timings'}
    if len(sys.argv)>1:
        previous=run(Path(sys.argv[1]));report['previous']=previous
        for a,b in zip(current,previous):
            assert a['catalog']==b['catalog']
            assert a['io']==b['io'], 'Host fallback must preserve its I/O behavior'
    print(json.dumps(report,indent=2,ensure_ascii=False))
