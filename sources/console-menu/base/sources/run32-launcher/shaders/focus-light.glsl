#include "alpine.glsl"
// The cover tint is interpolated once per frame in iz2Animate.
vec3 focusBackground(vec2 p){
 if(opt(33u)!=0u)return vec3(.045,.07,.132);
 float t=c.atlas[IZ2_WAVE]==IZ2_WAVE_MAGIC?uintBitsToFloat(c.atlas[IZ2_WAVE+1u]):c.motion.x;
 if(opt(3u)!=0u)t=0.;
 if(mountains()){
  bool muted=viewMode()!=0u||pairing()||c.piece.x!=0;
  vec3 sky=alpineSky(p,t,muted);
  // Let the entire moon recede behind long titles, without a dark text strip.
  if(!muted&&c.state.x<min(15u,c.library.x)){
   float width=float(c.atlas[524288u+c.state.x*32768u+25605u]);
   float dim=smoothstep(960.,1230.,width)*smoothstep(750.,1260.,p.x);
   sky=mix(sky,vec3(.055,.085,.19),.66*dim*(1.-smoothstep(380.,770.,p.y)));
  }
  return sky;
 }
 vec2 uv=p/vec2(1920,1080);
 bool ready=c.atlas[IZ2_ANIM]==IZ2_ANIM_MAGIC;
 vec3 tint=ready?uintBitsToFloat(uvec3(c.atlas[IZ2_TINT],c.atlas[IZ2_TINT+1u],c.atlas[IZ2_TINT+2u])):IZ2_DEFAULT_TINT;
 float origin=ready?uintBitsToFloat(c.atlas[IZ2_TINT_ORIGIN]):.37;
 vec2 sky=(uv-vec2(.79,.14))/vec2(.78,1.14);
 vec3 col=mix(vec3(.035,.047,.10),mix(vec3(.16,.23,.49),tint*.40,.40),1.0-smoothstep(0.0,1.0,length(sky)));
 vec2 wash=(uv-vec2(origin,.34))/vec2(.52,.64);
 col=mix(col,tint,.06*(1.0-smoothstep(0.0,.87,length(wash))));

 // Parallel blue ribbons cross the color field; their hue stays tied to IZ2S.
 float path=.87-.83*uv.x+.14*sin(uv.x*5.0+t*.65);
 float spread=.14+.095*sin(uv.x*6.0-t*.76);
 float band=(uv.y-path)/spread+.5;
 float lane=band*24.0;
 float strand=abs(fract(lane+.5)-.5);
 float aa=max(fwidth(lane),.025);
 float ribbon=(1.0-smoothstep(.04,.04+aa,strand))*smoothstep(-.01,.04,band)*(1.0-smoothstep(.96,1.01,band));
 float strength=mix(.28,.65,smoothstep(.08,.84,uv.x));
 col=mix(col,vec3(.39,.55,1),ribbon*strength*.46);
 col=mix(col,vec3(.025,.034,.078),smoothstep(.72,1.0,uv.y)*.65);
 if(opt(2u)==2u)col=vec3(.046,.072,.135);
 if(opt(2u)==0u&&opt(17u)==c.state.x+1u&&c.state.x<15u&&viewMode()==0u&&!pairing()&&c.piece.x==0){
  ivec2 at=clamp(ivec2(p*vec2(.266667,.266667)),ivec2(0),ivec2(511,287));
  uint offset=uint(at.y*512+at.x);
  uint rgb=c.atlas[0x170000u/4u+(offset>>1u)]>>((offset&1u)*16u);
  vec3 art=vec3((rgb>>11u)&31u,(rgb>>5u)&63u,rgb&31u)/vec3(31.,63.,31.);
  float a=opt(3u)!=0u?1.:smoothstep(0.,15.,float(opt(18u)));
  col=mix(col,art,a*smoothstep(.15,.83,uv.x)*(1.-smoothstep(.42,.82,uv.y))*.81);
 }
 float grain=fract(52.9829189*fract(dot(floor(p),vec2(.06711056,.00583715))));
 return col+(grain-.5)/255.0;
}
