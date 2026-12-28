/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NS1_NATIVE_INPUT_MAILBOX_H
#define NS1_NATIVE_INPUT_MAILBOX_H
#include <stdint.h>
#define NS1_INPUT_MAGIC UINT32_C(0x3149504e)
#define NS1_INPUT_BUTTONS 1u
#define NS1_INPUT_AXES 2u
#define NS1_INPUT_ATTRIBUTES 4u
/* Split-only input routing metadata. Keep the low controller attributes. */
#define NS1_SPLIT_PAD_ACTIVE UINT32_C(0x80000000)
#define NS1_SPLIT_PAD_ROUTE UINT32_C(0xffff0000)
#define NS1_SPLIT_PAD_GENERATION UINT32_C(0x03ff0000)
#define NS1_SPLIT_PAD_MOTION UINT32_C(0x04000000)
#define NS1_SPLIT_PAD_FRAME UINT32_C(0x78000000)
#define NS1_SPLIT_PAD_FRAME_STEP UINT32_C(0x08000000)
/* Parent-owned ordinary coherent CPU memory. Header is immutable after worker
 * publication. Only the serialized native callback writes samples. All shared
 * mutable fields use seq_cst atomics: an accepted even epoch spans no writer.
 * The epoch is an observation stamp, never resource-release/join evidence. */
typedef struct {
 uint32_t magic,version,bytes,flags;
 uint64_t epoch,buttons;
 int32_t axes[4];
 uint32_t attributes,reserved;
 uint64_t samples;
} Ns1NativeInputMailbox;
typedef struct {
 uint64_t epoch,buttons,samples;
 int32_t axes[4];
 uint32_t attributes;
} Ns1NativeInputSample;
#ifdef __cplusplus
static_assert(sizeof(Ns1NativeInputMailbox)==64);
#else
_Static_assert(sizeof(Ns1NativeInputMailbox)==64,"Native input mailbox");
#endif
static inline int ns1_input_valid(const Ns1NativeInputMailbox*m){
 return m&&((uintptr_t)m&7)==0&&m->magic==NS1_INPUT_MAGIC&&m->version==1&&
  m->bytes==sizeof *m&&!(m->flags&~7u)&&!m->reserved;
}
static inline void ns1_input_initialize(Ns1NativeInputMailbox*m,uint32_t flags){
 *m=(Ns1NativeInputMailbox){0};m->magic=NS1_INPUT_MAGIC;m->version=1;m->bytes=sizeof *m;m->flags=flags;
}
static inline void ns1_input_publish(Ns1NativeInputMailbox*m,uint64_t buttons,const int32_t axes[4],uint32_t attributes){
 __atomic_fetch_add(&m->epoch,1,__ATOMIC_SEQ_CST);
 __atomic_store_n(&m->buttons,buttons,__ATOMIC_SEQ_CST);
 for(unsigned i=0;i<4;i++)__atomic_store_n(m->axes+i,axes[i],__ATOMIC_SEQ_CST);
 __atomic_store_n(&m->attributes,attributes,__ATOMIC_SEQ_CST);
 __atomic_fetch_add(&m->samples,1,__ATOMIC_SEQ_CST);
 __atomic_fetch_add(&m->epoch,1,__ATOMIC_SEQ_CST);
}
static inline int ns1_input_read(const Ns1NativeInputMailbox*m,Ns1NativeInputSample*out){
 if(!out||!ns1_input_valid(m))return 0;
 const uint64_t before=__atomic_load_n(&m->epoch,__ATOMIC_SEQ_CST);
 if(before&1)return 0;
 Ns1NativeInputSample value={0};value.epoch=before;
 value.buttons=__atomic_load_n(&m->buttons,__ATOMIC_SEQ_CST);
 for(unsigned i=0;i<4;i++)value.axes[i]=__atomic_load_n(m->axes+i,__ATOMIC_SEQ_CST);
 value.attributes=__atomic_load_n(&m->attributes,__ATOMIC_SEQ_CST);
 value.samples=__atomic_load_n(&m->samples,__ATOMIC_SEQ_CST);
 if(before!=__atomic_load_n(&m->epoch,__ATOMIC_SEQ_CST))return 0;
 *out=value;return 1;
}
#endif
