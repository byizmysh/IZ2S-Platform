"""Checked native build hooks for menu layers; application pipelines stay intact."""

def once(source, before, after):
    if source.count(before)!=1:
        raise ValueError('Menu renderer anchor changed: '+before[:120])
    return source.replace(before,after,1)

def main(source):
    source=once(source,'#include "menu-pipeline-cache.h"', '''#include "menu-pipeline-cache.h"
extern bool iz2_layered_menu_identity(const void *image,size_t bytes,u8 key[32]);''')
    source=once(source,'    iz2_cache_install(c,key,image,image_bytes);', '''    const bool layered=iz2_layered_menu_identity(image,image_bytes,key);
    iz2_cache_install(c,key,layered?NULL:image,layered?0:image_bytes);''')
    return once(source, '    result=(u32)iz_run_with_menu_snapshot(c,false);',
                '    result=(u32)iz_run_with_menu_snapshot(c,layered);')

def catalog(source):
    source=once(source,'typedef struct {\n u64 shaders[7],pipeline,', '''#include <switch/crypto/sha256.h>
#include "menu-layers.inc"
extern void iz2_menu_pipeline_label(const char *name);
bool iz2_layered_menu_identity(const void *image,size_t bytes,u8 key[32]){
 if(!image||bytes!=IZ2_LAYER_IMAGE_BYTES)return false;
 u8 digest[32];sha256CalculateHash(digest,image,bytes);
 if(memcmp(digest,iz2_layer_image_digest,32))return false;
 if(key)memcpy(key,iz2_layer_cache_key,32);
 return true;
}
typedef struct {
 bool layered;
 u64 layer_shader[IZ2_RENDER_LAYERS][2],layer_pipeline[IZ2_RENDER_LAYERS];
 u64 shaders[7],pipeline,''')
    source=once(source,' for(unsigned i=0;i<6;i++){\n  if(h->version',
                ' for(unsigned i=0;i<6;i++){\n  if(g->layered&&i<2)continue;\n  if(h->version')
    source=once(source,' u32 rc=VK(c,F_CREATE_GRAPHICS,c->device,0,1,info,0,&g->pipeline,0,0);if(rc)return rc;', ''' u32 rc=0;
 if(g->layered){
  for(unsigned layer=0;layer<IZ2_RENDER_LAYERS;layer++){
   // Static per-pipeline clipping, no per-frame CPU state or extra commands.
   memcpy(scissor,iz2_layer_scissors[layer],sizeof scissor);
   for(unsigned role=0;role<2;role++){
    u8 shader[40];st(shader,sizeof shader,16);
    Q(shader,24,iz2_layer_code[layer][role].bytes);Q(shader,32,P(iz2_layer_code[layer][role].code));
    rc=VK(c,F_CREATE_SHADER,c->device,shader,0,&g->layer_shader[layer][role],0,0,0,0);if(rc)return rc;
    Q(stages,role*48+24,g->layer_shader[layer][role]);
   }
   // Premultiplied color, remaining destination contribution, opaque output.
   W(attachment,0,layer?1:0);W(attachment,4,1);W(attachment,8,7);
   W(attachment,16,0);W(attachment,20,1);
   iz2_menu_pipeline_label(iz2_layer_names[layer]);
   rc=VK(c,F_CREATE_GRAPHICS,c->device,0,1,info,0,&g->layer_pipeline[layer],0,0);
   iz2_menu_pipeline_label(NULL);if(rc)return rc;
  }
 }else{
  rc=VK(c,F_CREATE_GRAPHICS,c->device,0,1,info,0,&g->pipeline,0,0);if(rc)return rc;
 }''')
    source=once(source,' CALL(c,F_BIND_PIPELINE,command,0,g->pipeline,0,0,0,0,0);CALL(c,F_DRAW,command,3,1,0,0,0,0,0);CALL(c,F_END_RENDER,command,0,0,0,0,0,0,0);', ''' if(g->layered){
  for(unsigned layer=0;layer<IZ2_RENDER_LAYERS;layer++){
   CALL(c,F_BIND_PIPELINE,command,0,g->layer_pipeline[layer],0,0,0,0,0);
   CALL(c,F_DRAW,command,3,1,0,0,0,0,0);
  }
 }else{
  CALL(c,F_BIND_PIPELINE,command,0,g->pipeline,0,0,0,0,0);CALL(c,F_DRAW,command,3,1,0,0,0,0,0);
 }
 CALL(c,F_END_RENDER,command,0,0,0,0,0,0,0);''')
    source=once(source,' if(g->pipeline)CALL(c,F_DESTROY_PIPELINE', ''' for(unsigned layer=0;layer<IZ2_RENDER_LAYERS;layer++){
  if(g->layer_pipeline[layer])CALL(c,F_DESTROY_PIPELINE,c->device,g->layer_pipeline[layer],0,0,0,0,0,0);
  for(unsigned role=0;role<2;role++)if(g->layer_shader[layer][role])
   CALL(c,F_DESTROY_SHADER,c->device,g->layer_shader[layer][role],0,0,0,0,0,0);
 }
 if(g->pipeline)CALL(c,F_DESTROY_PIPELINE''')
    source=once(source,' g->layout=c->menu_layout;g->descriptor=c->menu_descriptor;', ''' g->layout=c->menu_layout;g->descriptor=c->menu_descriptor;
 // Only the exact validated factory image opts in. Hot updates and every IZA
 // application retain their own shaders and their existing ABI/CRC checks.
 g->layered=iz2_layered_menu_identity(image,h->total_bytes,NULL);''')
    return once(source, '\nstatic u32 present(IzContext*c,const u64*commands){',
                '\n#include "menu-startup-screen.h"\nstatic u32 present(IzContext*c,const u64*commands){')
