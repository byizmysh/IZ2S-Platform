#version 450
#extension GL_GOOGLE_include_directive : require
// Small, read-only view of the first page. No full menu code or font loops.
layout(set=0,binding=0,std430) readonly buffer Controls { uint words[]; } s;
layout(location=0) out vec4 color;
#define IZ_FIRST_SKY
#include "alpine.glsl"
#include "icon-filter.glsl"
float fill(float d){return 1.-smoothstep(-.8,.8,d);}
float line(float d,float w){return fill(abs(d)-w);}
float stroke(vec2 p,vec2 a,vec2 b){vec2 v=b-a;return length(p-a-v*clamp(dot(p-a,v)/dot(v,v),0.,1.));}
#include "mouse.glsl"
float maskAt(ivec2 p,uint offset,int stride,int height){
 if(p.x<0||p.y<0||p.x>=stride||p.y>=height)return 0.;
 uint i=uint(p.x+p.y*stride);
 return float((s.words[offset+i/4u]>>((i&3u)*8u))&255u)/255.;
}
float box(vec2 p,vec2 size,float r){
 vec2 q=abs(p)-size+r;
 return length(max(q,0.))+min(max(q.x,q.y),0.)-r;
}
void main(){
 vec2 p=gl_FragCoord.xy;
 const uint tiles=256u+524288u;
 vec3 ink=vec3(.94,.97,1.),lime=vec3(.76,1.,.34);
 vec3 col=alpineSky(p,0.,false);
 ivec2 pt=ivec2(p);
 if(p.x<159.&&p.y<130.)col=mix(col,lime,mouse((p-vec2(66,49))/.45,0.));
 col=mix(col,ink,maskAt(pt-ivec2(158,62),256u,256,64));
 col=mix(col,vec3(.7,.77,.88),maskAt(pt-ivec2(289,72),256u+4096u,256,64));
 if(p.x>68.&&p.x<1852.&&abs(p.y-950.)<1.)col=mix(col,ink,.17);
 col=mix(col,ink,maskAt(pt-ivec2(68,1002),256u+8192u,512,64));
 // Same split 4-bit title mask as libTitle, with the icon between both parts.
 if(s.words[28]>0u&&p.y>230.&&p.y<378.&&s.words[tiles+25607u]==0x34495a48u){
  ivec2 h=pt-ivec2(68,315-int(min(s.words[tiles+25606u],104u))/2);
  if(h.x>=0&&h.x<1024&&h.y>=0&&h.y<104){
   uint n=uint(h.x+1024*h.y);
   uint first=h.y<64?8192u:18432u;
   col=mix(col,ink,float((s.words[tiles+first+(n>>3u)]>>((n&7u)*4u))&15u)/15.);
  }
 }
 int index=int(floor((p.x-62.)/256.));
 if(index>=0&&index<7&&uint(index)<min(s.words[28],7u)){
  uint tile=tiles+uint(index)*32768u;
  vec2 q=p-vec2(190.+256.*float(index),728.);
  float d=box(q,vec2(109),21.);
  if(index==0){
   col=mix(col,lime,.18*(1.-smoothstep(4.,22.,d)));
   col=mix(col,lime,line(d-8.,3.));
  }
  if(d<.8){
   vec4 icon=focusIcon(q,vec2(0),tile-256u,218.);
   col=mix(col,mix(vec3(.13,.21,.33),icon.rgb,icon.a),fill(d));
  }
  col=mix(col,ink,line(d,.8)*.25);
  ivec2 t=ivec2(floor(q+vec2(108,-126)));
  if(t.x>=0&&t.x<216)col=mix(col,ink,maskAt(t,tile,512,60));
 }
 color=vec4(col,1.);
}
