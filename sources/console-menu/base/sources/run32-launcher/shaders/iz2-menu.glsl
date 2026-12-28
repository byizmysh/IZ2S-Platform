vec3 iz2AppVersion(vec2 p,vec3 col,uint slot,vec2 origin){
 uint base=IZ2_MENU_VERSIONS+4u*slot;
 if((c.atlas[base]&255u)==0u)return col;
 const float scale=.92;
 float width=loadAdvance(96u+86u)+3.0;
 for(uint i=0u;i<15u;i++){
  uint ch=(c.atlas[base+i/4u]>>((i&3u)*8u))&255u;
  if(ch<32u||ch>126u)break;
  width+=loadAdvance(96u+ch-32u);
 }
 width=width*scale+24.0;
 float d=box(p,origin+vec2(width*.5,0),vec2(width*.5,18),9);
 if(d>1.0)return col;
 col=mix(col,vec3(.19,.26,.38),fill(d)*.65);
 col=mix(col,vec3(.53,.68,.82),line(d,.7)*.35);
 vec2 q=(p-origin-vec2(12,-15))/scale;
 float ink=loadProgressGlyph(q,86u,1u),x=loadAdvance(96u+86u)+3.0;
 for(uint i=0u;i<15u;i++){
  uint ch=(c.atlas[base+i/4u]>>((i&3u)*8u))&255u;
  if(ch<32u||ch>126u)break;
  uint glyph=ch-32u;
  if(q.x>=x-1.0&&q.x<x+32.0)ink=max(ink,loadProgressGlyph(q-vec2(x,0),glyph,1u));
  x+=loadAdvance(96u+glyph);
 }
 return mix(col,vec3(.80,.87,.95),ink);
}
// Integer origins are pixel edges. Sample the coverage at texel centres
// so the small history text stays sharp and cannot bleed into adjacent rows.
float iz2ActivityText(vec2 p,vec2 origin,uint row,uint x,uint y,uint width){
 return packedCoverage(p-origin-.5,ivec2(width,28),IZ2_ACTIVITY_TEXT,
                       (row*64u+y)*1024u+x,1024u,2u);
}
// The standalone launcher publishes the SD import receipt in this shared slot.
const uint CORE_FTP=CORE_GRID+4u;
// The native text lives below the legacy bitmap glyphs.
const uint CORE_FTP_TEXT=CORE_FTP+(1024u*48u-32u)/4u;
float iz2AddMask(vec2 p,vec2 origin,uint base,uvec2 size){
 vec2 q=p-origin;
 if(any(lessThan(q,vec2(0)))||any(greaterThanEqual(q,vec2(size))))return 0.0;
 uint index=uint(q.y)*size.x+uint(q.x);
 uint pixel=(c.atlas[base+index/4u]>>(8u*(index%4u)))&255u;
 return float(pixel)/255.0;
}
float iz2LocalAddText(vec2 p,vec2 origin,uint line){
 return iz2AddMask(p,origin,CORE_LOCAL_ADD+1u+line*12288u,uvec2(1024,48));
}
bool iz2LocalGrid(){return c.piece.x!=0&&c.atlas[CORE_GRID]==0x495a4752u;}
vec3 iz2StoreVersion(vec2 cardPoint,vec3 col,uint card){
 const uint versions=CORE_LOCAL_ADD+37290u;
 bool installed=(c.atlas[versions+60u]&(1u<<card))!=0u;
 if((c.atlas[versions+card*4u]&255u)==0u)return col;
 vec2 local=(cardPoint-vec2(-82,73))/.50;
 float ink=0.0;
 if(local.x>=0.0&&local.x<285.0&&local.y>=0.0&&local.y<34.0){
  uint index=uint(local.x/19.0);
  if(index==0u)ink=focusAscii(local,vec2(0),118u);
  else{
   uint at=index-1u;
   uint ch=(c.atlas[versions+card*4u+at/4u]>>(8u*(at%4u)))&255u;
   if(ch>=32u&&ch<=126u)ink=focusAscii(local,vec2(float(index)*19.0,0),ch);
  }
 }
 vec3 green=vec3(.62,.9,.67);
 col=mix(col,installed?green:INK,ink);
 if(installed){
  vec2 mark=cardPoint-vec2(71,81);
  float tick=min(stroke(mark,vec2(-5,0),vec2(-1,4)),stroke(mark,vec2(-1,4),vec2(6,-5)));
  col=mix(col,green,fill(tick-.8));
 }
 return col;
}

vec3 iz2LaunchTransition(vec2 p,vec3 col){
 float phase=clamp(c.transition.x,0.0,1.0);
 if(phase<=0.0)return col;
 if(c.transition.y==0.0||c.state.x>=min(c.library.x,15u))return col*(1.0-phase);
 float progress=smoothstep(0.0,.83,phase);
 vec2 origin=c.piece.x==0?tileCenter(c.rows[11]%pageSize()):focusCardCenter(float(c.rows[11]));
 origin.y-=24.0+clamp(uintBitsToFloat(c.rows[13]),0.0,iz2ScrollMax());
 vec2 center=mix(origin,vec2(960,540),progress);
 vec2 halfSize=mix(c.piece.x==0?vec2(tileHalf()):FOCUS_CARD_HALF*1.03,vec2(970,550),progress);
 float panel=fill(box(p,center,halfSize,17.0*(1.0-progress)));
 uint base=slotBase(c.state.x);
 vec3 tint=iz2CoverAccent(iz2CoverKind(base,c.state.x));
 float glow=1.0-smoothstep(0.0,1020.0,length(p-center));
 vec3 screen=mix(vec3(.032,.041,.086),tint,.29*glow);
 vec4 mark=appIcon(p,center-vec2(0,22),base,mix(194.0,246.0,progress),INK);
 screen=mix(screen,mark.rgb,mark.a);
 col=mix(col,screen,panel*smoothstep(0.0,.23,phase));
 return col*(1.0-smoothstep(.70,1.0,phase));
}
