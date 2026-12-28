// The cold page and the live menu share the same bounded 36 KiB icon slot.
#ifdef IZ_FIRST_SKY
#define ICON_WORD(i) s.words[256u+(i)]
#else
#define ICON_WORD(i) c.atlas[(i)]
#endif
bool hdIcon(uint base){return ICON_WORD(base+25639u)==0x32444849u;}
vec3 hdColor(uint bits){
 return vec3(bits&63u,(bits>>6u)&127u,(bits>>13u)&127u)/vec3(63.,127.,127.);
}
vec4 focusIconPixel(ivec2 q,uint base,bool hd){
 uint at=base+16384u;
 if(hd){
  uvec2 xy=uvec2(clamp(q,ivec2(0),ivec2(255)));
  uint block=(xy.y>>2u)*64u+(xy.x>>2u);
  uint endpoints=ICON_WORD(at+block*2u);
  uint weights=ICON_WORD(at+block*2u+1u);
  uint extra=ICON_WORD(at+8192u+block/4u)>>((block&3u)*8u);
  uint shift=(xy.y&3u)*8u+(xy.x&3u)*2u;
  vec3 a=hdColor((endpoints&65535u)|(extra<<16u));
  vec3 b=hdColor((endpoints>>16u)|(extra<<12u&0xf0000u));
  return vec4(mix(a,b,float((weights>>shift)&3u)/3.),1.);
 }
 q=clamp(q,ivec2(0),ivec2(95));
 vec4 v=unpackUnorm4x8(ICON_WORD(at+uint(q.y*96+q.x)));
 return vec4(v.rgb*v.a,v.a);
}
vec4 focusIcon(vec2 p,vec2 center,uint base,float size){
 vec2 unit=(p-center)/size+.5;
 if(any(lessThan(unit,vec2(0)))||any(greaterThanEqual(unit,vec2(1))))return vec4(0);
 bool hd=hdIcon(base);
 vec2 uv=unit*(hd?256.:96.)-.5;
 ivec2 q=ivec2(floor(uv));vec2 f=fract(uv);
 vec4 v=mix(mix(focusIconPixel(q,base,hd),focusIconPixel(q+ivec2(1,0),base,hd),f.x),
            mix(focusIconPixel(q+ivec2(0,1),base,hd),focusIconPixel(q+ivec2(1),base,hd),f.x),f.y);
 if(v.a>0.)v.rgb/=v.a;
 return v;
}
#undef ICON_WORD
