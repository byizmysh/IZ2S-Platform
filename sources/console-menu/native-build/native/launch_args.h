#ifndef NS1_PORTABLE_LAUNCH_ARGS_H
#define NS1_PORTABLE_LAUNCH_ARGS_H
#include <stddef.h>
#include <stdint.h>
#define NS1_PORTABLE_ARGS_MAGIC UINT32_C(0x3141524e)
#define NS1_PORTABLE_ARGS_COUNT 16u
#define NS1_PORTABLE_ARGS_TEXT 16384u
/* hbx_ctx.args[0] points to this immutable parent-owned descriptor and args[1]
 * is its exact size. Optional args[2]/args[3] carry the current qualified SDK
 * base/byte span; see sdk_context.h. No historical pointer is serialized. The current native launcher adapter must validate that
 * entire range belongs to its retained data before starting the engine worker.
 * Offsets/lengths describe argv bytes, excluding each terminating zero.
 * Paths are opaque UTF-8 bytes; spaces, quotes and backslashes are not syntax.
 */
typedef struct {
 uint32_t magic,version,bytes,argc;
 uint32_t offsets[NS1_PORTABLE_ARGS_COUNT],lengths[NS1_PORTABLE_ARGS_COUNT];
 char text[NS1_PORTABLE_ARGS_TEXT];
} Ns1PortableLaunchArgs;
_Static_assert(sizeof(Ns1PortableLaunchArgs)==16528,"NS1 native launch arguments ABI 1");
/* Validate the complete descriptor before writing either output. A copy into
 * engine-owned data removes dependence on later changes of the parent's text.
 * Descriptor and outputs are distinct owned ranges, guaranteed by the caller.
 */
static inline int ns1_portable_copy_arguments(const Ns1PortableLaunchArgs*src,
 char*text,size_t capacity,char**argv,size_t slots){
 if(!src||!text||!argv||src->magic!=NS1_PORTABLE_ARGS_MAGIC||src->version!=1||
    src->bytes!=sizeof *src||!src->argc||src->argc>NS1_PORTABLE_ARGS_COUNT||src->argc>slots)return -1;
 size_t end=0;
 for(uint32_t i=0;i<src->argc;i++){
  size_t off=src->offsets[i],n=src->lengths[i];
  if(off!=end||n>=sizeof src->text||off>=sizeof src->text||n>=sizeof src->text-off)return -1;
  for(size_t j=0;j<n;j++)if(!src->text[off+j])return -1;
  if(src->text[off+n]||(!i&&!n))return -1;
  end=off+n+1;
 }
 for(uint32_t i=src->argc;i<NS1_PORTABLE_ARGS_COUNT;i++)if(src->offsets[i]||src->lengths[i])return -1;
 if(end>capacity)return -1;
 for(size_t i=0;i<end;i++)text[i]=src->text[i];
 for(uint32_t i=0;i<src->argc;i++)argv[i]=text+src->offsets[i];
 return (int)src->argc;
}
#endif
