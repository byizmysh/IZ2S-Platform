#!/usr/bin/env python3
"""Exercise production pipeline/command/cleanup code with Vulkan fault injection."""
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys

here=Path(__file__).resolve().parent
root=here.parents[1]/'base'
out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
runpy.run_path(str(here/'build.py'))['build'](out/'layers',out/'menu-layers.inc',root)
raw=(root/'engines/iz2s-core/source/izlauncher/legacy/native/launcher.c').read_text()
source=runpy.run_path(str(here/'integrate.py'))['catalog'](raw)
def function(name):
    m=re.search(r'(?:static )?(?:void|bool|u32) '+name+r'\([^)]*\)\{',source)
    assert m,name
    end=m.end();depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[m.start():end]+'\n'
gpu=re.search(r'typedef struct \{\n bool layered;.*?\} Gpu;',source,re.S)[0]
abi=(root/'engines/iz2s-core/source/izlauncher/legacy/native/abi.h').read_text()
abi=abi[abi.index('enum { SEC_STATE'):abi.index('typedef struct IzContext')]
abi='#include <stdint.h>\n#include <stdbool.h>\ntypedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;\n#define IZ_MAX_IMAGES 8\n'+abi
abi+='typedef struct {u64 device,command_pool,images[IZ_MAX_IMAGES],views[IZ_MAX_IMAGES];u32 image_count;} IzContext;\n'
(out/'abi-test.h').write_text(abi)
program=r'''
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <openssl/sha.h>
#include <vulkan/vulkan.h>
#include "abi-test.h"
#include "menu-layers.inc"
#undef CALL
#define CALL(c,n,a,b,d,e,f,g,h,i) mock(n,(u64[]){(u64)(uintptr_t)(a),(u64)(uintptr_t)(b),(u64)(uintptr_t)(d),(u64)(uintptr_t)(e),(u64)(uintptr_t)(f),(u64)(uintptr_t)(g),(u64)(uintptr_t)(h),(u64)(uintptr_t)(i)})
#define P(v) ((u64)(uintptr_t)(v))
#define W(p,o,v) (*(u32*)((u8*)(p)+(o))=(u32)(v))
#define Q(p,o,v) (*(u64*)((u8*)(p)+(o))=(u64)(v))
#define GET(p,o) (*(u32*)((u8*)(p)+(o)))
#define VK(c,f,a,b,d,e,g,h,i,j) ((u32)CALL(c,f,a,b,d,e,g,h,i,j))
static unsigned operations,fail_at,next_handle,live,draws,graphics,dispatches,barriers;
static bool layered,seen_input_barrier,early;
static unsigned handles[1024];
static void release(u64 h){assert(h&&h<1024&&handles[h]);handles[h]=0;live--;}
static u64 mock(unsigned n,u64 a[8]){
 if(n==F_CREATE_SHADER||n==F_CREATE_GRAPHICS||n==F_CREATE_COMPUTE||n==F_ALLOCATE_COMMANDS){
  if(++operations==fail_at)return 7;
  unsigned slot=n==F_CREATE_SHADER?3:n==F_ALLOCATE_COMMANDS?2:5;
  if(n==F_CREATE_GRAPHICS){
   const VkGraphicsPipelineCreateInfo *p=(void*)(uintptr_t)a[3];
   assert(p->stageCount==2&&p->pStages[0].module&&p->pStages[1].module);
   assert(p->pInputAssemblyState->topology==VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
   assert(p->pRasterizationState->cullMode==VK_CULL_MODE_NONE);
   const VkRect2D *clip=p->pViewportState->pScissors;
   assert(p->pViewportState->scissorCount==1);
   const unsigned full[]={0,0,1920,1080};
   const unsigned *expected=layered?iz2_layer_scissors[graphics]:full;
   assert(!memcmp(clip,expected,sizeof *clip));
   const VkPipelineColorBlendAttachmentState *b=p->pColorBlendState->pAttachments;
   assert(b->blendEnable==(layered&&graphics>0));
   if(b->blendEnable)assert(b->srcColorBlendFactor==VK_BLEND_FACTOR_ONE&&b->dstColorBlendFactor==VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA&&b->srcAlphaBlendFactor==VK_BLEND_FACTOR_ZERO&&b->dstAlphaBlendFactor==VK_BLEND_FACTOR_ONE);
   graphics++;
  }
  u64 h=++next_handle;assert(h<1024);handles[h]=1;live++;*(u64*)(uintptr_t)a[slot]=h;return 0;
 }
 if(n==F_DESTROY_SHADER||n==F_DESTROY_PIPELINE){release(a[1]);return 0;}
 if(n==F_FREE_COMMANDS){assert(a[2]==1);release(*(u64*)(uintptr_t)a[3]);return 0;}
 if(n==F_DISPATCH){dispatches++;seen_input_barrier=false;}
 if(n==F_BARRIER){
  const VkDependencyInfo *dep=(void*)(uintptr_t)a[1];
  if(dep->memoryBarrierCount){const VkMemoryBarrier2 *b=dep->pMemoryBarriers;
   if(b->srcStageMask==VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT&&(b->dstStageMask&VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT)&&(b->dstStageMask&VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT))seen_input_barrier=true;
  }barriers++;
 }
 if(n==F_DRAW){assert(a[1]==3&&a[2]==1&&(early||seen_input_barrier));draws++;}
 return 0;
}
static void sha256CalculateHash(void *out,const void *data,size_t bytes){SHA256(data,bytes,out);}
static void iz2_menu_pipeline_label(const char *name){(void)name;}
'''
program+=function('st')+gpu+'\n'+function('iz2_layered_menu_identity')
for name in ['pipelines','bind_set','memory_barrier','image_barrier','command_allocate','dispatch','record_draw','free_draw_commands','free_frame_commands','record_draw_commands','record','destroy']:
    program+=function(name)
program+=r'''
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));size_t size=ftell(f);rewind(f);
 u8 *image=malloc(size);assert(image&&fread(image,1,size,f)==size&&!fclose(f));
 u8 key[32];assert(iz2_layered_menu_identity(image,size,key));assert(!memcmp(key,iz2_layer_cache_key,32));
 assert(!iz2_layered_menu_identity(image,size-1,key));image[size-1]^=1;assert(!iz2_layered_menu_identity(image,size,key));image[size-1]^=1;
 IzContext c={.device=1,.image_count=3};const IzAppHeader *h=(const void*)image;
 unsigned cases=0;
 for(unsigned mode=0;mode<2;mode++){
  unsigned limit=1;
  for(unsigned failure=0;failure<=limit;failure++){
   operations=next_handle=live=draws=graphics=dispatches=barriers=0;memset(handles,0,sizeof handles);
   fail_at=failure;layered=mode;seen_input_barrier=false;
   Gpu g={.layered=mode,.layout=1,.descriptor=1};
   u32 rc=pipelines(&c,h,image,&g);if(!rc)rc=record(&c,h,&g);
   if(!failure){assert(!rc);limit=operations;assert(graphics==(mode?IZ2_RENDER_LAYERS:1));assert(draws==3*(mode?IZ2_RENDER_LAYERS:1));assert(dispatches==6);}
   else assert(rc==7);
   destroy(&c,&g);assert(!live);assert(!memcmp(&g,&(Gpu){0},sizeof g));cases++;
  }
 }
 IzAppHeader quick={0};
 quick.section[SEC_VERTEX].bytes=IZ_FIRST_VERT_BYTES;
 quick.section[SEC_FRAGMENT].offset=IZ_FIRST_VERT_BYTES;
 quick.section[SEC_FRAGMENT].bytes=IZ_FIRST_FRAG_BYTES;
 early=true;layered=false;
 for(unsigned failure=0;failure<=6;failure++){
  operations=next_handle=live=draws=graphics=dispatches=barriers=0;memset(handles,0,sizeof handles);
  fail_at=failure;
  Gpu g={.layout=1,.descriptor=1};
  u32 rc=pipelines(&c,&quick,(const u8*)iz_first_shader,&g);
  if(!rc)rc=record_draw_commands(&c,&g);
  if(!failure)assert(!rc&&graphics==1&&draws==3&&!dispatches&&operations==6);
  else assert(rc==7);
  destroy(&c,&g);assert(!live);cases++;
 }
 free(image);printf("{\"passed\":true,\"faultAndSuccessCases\":%u,\"checks\":[\"exact menu hash and truncation\",\"layer and IZA paths\",\"compute before vertex and fragment\",\"blend ABI\",\"all partial allocations released\"]}\n",cases);
}
'''
(out/'native-test.c').write_text(program)
subprocess.run(['cc','-std=c11','-O1','-g','-fsanitize=address,undefined','-I',str(root/'engines/iz2s-core/source/izlauncher/legacy/native'),str(out/'native-test.c'),'-lcrypto','-o',str(out/'native-test')],check=True)
subprocess.run([str(out/'native-test'),str(root/'engines/iz2s-core/runtime/package/iz2s/izlauncher.iza')],check=True)
