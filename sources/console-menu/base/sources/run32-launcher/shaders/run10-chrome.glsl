#include "mouse.glsl"
// Shared DejaVu Sans typography from the existing progress atlas (21 px).
// Origins use measured ink bounds, rather than the padded 32 px glyph cells.
float chromeWord(vec2 p,vec2 origin,uint text[12],uint count,float scale){
 vec2 q=(p-origin)/scale;
 if(q.y<0.0||q.y>32.0||q.x<-.5||q.x>300.0)return 0.0;
 float ink=0.0,cursor=0.0;
 for(uint i=0u;i<count;i++){
  uint glyph=text[i]-32u;
  ink=max(ink,loadProgressGlyph(q-vec2(cursor,0),glyph,1u));
  cursor+=loadAdvance(96u+glyph);
 }
 return ink;
}
float chromeKey(vec2 p,vec2 center,uint ch){
 float halfWidth=ch==65u?7.5:ch==66u?7.0:7.0;
 return loadProgressGlyph((p-center)/1.15+vec2(halfWidth,17.5),ch-32u,1u);
}
void menuHeader(vec2 p,inout vec3 col){
 if(p.x>=76.0&&p.x<149.0&&p.y>=66.0&&p.y<126.0)
  col=mix(col,vec3(.76,1.0,.34),mouse((p-vec2(76,68))/.40,c.motion.x*.10));
 if(p.x>=158.0&&p.x<370.0&&abs(p.y-95.0)<27.0){
  const uint letters[4]=uint[4](41u,58u,18u,51u); // IZ2S
  vec2 title=(p-vec2(158,70))/1.52;
  float ink=0.0,advance=0.0;
  for(uint i=0u;i<4u;i++){
   uint letter=letters[i];
   ink=max(ink,loadProgressGlyph(title-vec2(advance,0),letter,0u));
   advance+=loadAdvance(letter)+1.1;
  }
  col=mix(col,vec3(.94,.97,1),ink);
  float badge=box(p,vec2(324,95),vec2(50,17),8);
  col=mix(col,vec3(.38,.52,.23),fill(badge)*.42);
  col=mix(col,vec3(.76,1.0,.34),line(badge,.7)*.45);
  const uint revision[12]=uint[12](48u,46u,54u,46u,48u,45u,50u,0u,0u,0u,0u,0u);
  float version=chromeWord(p,vec2(324,95)-vec2(37.,17.5)*.98,revision,7u,.98);
  col=mix(col,vec3(.82,1.0,.58),version);
 }
 float glass=box(p,vec2(1467.0-iz2HeaderShift(),95),vec2(382,37),37.0);
 col=mix(col,vec3(.15,.20,.39),fill(glass)*.36);
 col=mix(col,vec3(.75,.85,1),line(glass,.65)*.23);
}

void iz2BatteryDraw(vec2 p,inout vec3 col){
 vec2 q=p-vec2(1820,80);
 if(any(greaterThan(abs(q),vec2(33,18))))return;
 bool valid=iz2BatteryAvailable();uint state=c.atlas[IZ2_BATTERY+1u];
 uint level=min(state&255u,100u);
 bool charging=valid&&(state&256u)!=0u;
 vec3 ink=!valid?MUTED:charging?vec3(.69,.94,.64):level<=15u?vec3(1,.73,.46):INK;
 float outline=line(box(q,vec2(0),vec2(23,13),5.),1.55);
 float tip=fill(box(q,vec2(29,0),vec2(1.8,5.),1.7));
 col=mix(col,ink,max(outline,tip));
 if(valid&&level>0u){
  float w=max(1.,35.*float(level)/100.);
  col=mix(col,ink,fill(box(q,vec2(-17.5+w*.5,0),vec2(w*.5,7.5),min(1.6,w*.5))));
 }
 if(charging){
  float bolt=min(stroke(q,vec2(2,-7),vec2(-3,0)),min(stroke(q,vec2(-3,0),vec2(3,0)),stroke(q,vec2(3,0),vec2(-2,7))));
  col=mix(col,vec3(.06,.09,.16),fill(bolt-1.35));
 }
}
void menuFooter(vec2 p,inout vec3 col){
 if(p.y<970.0||p.y>1040.0)return;
 if(c.rows[1]!=0u||c.rows[14]!=0u||c.bagMeta.y!=0u)return;
 const uint openLabel[12]=uint[12](79u,112u,101u,110u,0u,0u,0u,0u,0u,0u,0u,0u);
 bool picker=c.piece.x!=0;uint count=focusCount(picker);
#ifdef IZ_CORE_LOCAL_ADD
 const uint addGrid=(0x704000u+98308u-1024u)/4u;
 if(picker&&c.atlas[addGrid]==0x495a4752u)count=c.atlas[addGrid+1u];
#endif
 bool appSelected=!picker&&c.state.x<min(c.library.x,15u)&&focusOrdinal(c.state.x,false)<count;
 uint shortcut=appSelected?c.atlas[slotBase(c.state.x)+25634u]:0u;
 bool showA=count>0u&&(picker||appSelected)&&shortcut!=4u,showB=picker,showX=!picker;
#ifdef IZ_CORE_LOCAL_ADD
 const uint storeMeta=(0x704000u-1024u)/4u;
 if(picker&&c.atlas[addGrid]==0x495a4752u){
  uint selected=c.atlas[addGrid+2u]%15u;
  if((c.atlas[storeMeta+37350u]&(1u<<selected))!=0u)showA=false;
 }
#endif
 float cursor=95.0;vec2 a=vec2(cursor,1008),b,x;
 if(showA&&shortcut!=0u){
  col=mix(col,INK,line(length(p-a)-19.0,1.4));col=mix(col,INK,chromeKey(p,a,65u));
  col=mix(col,INK,appSettingsText(p,a+vec2(35,-13),shortcut<=2u?14u:12u,.86));
  cursor+=shortcut<=2u?145.0:220.0;
 }else if(showA){ivec4 caption=picker?F_INSTALL:appSelected?F_OPEN:F_ADDSMALL;col=mix(col,INK,line(length(p-a)-19.0,1.4));col=mix(col,INK,chromeKey(p,a,65u));col=mix(col,INK,(!picker&&appSelected?chromeWord(p,a+vec2(35,-19.5*1.15),openLabel,4u,1.15):focusText(p,a+vec2(35,-float(caption.w)*.5),caption,1)));cursor+=35.0+float(caption.z)+48.0;}
 b=vec2(cursor,1008);
 if(showB){col=mix(col,INK,line(length(p-b)-19.0,1.4));col=mix(col,INK,chromeKey(p,b,66u));col=mix(col,INK,focusText(p,b+vec2(35,-float(F_BACK.w)*.5),F_BACK,1));cursor+=35.0+float(F_BACK.z)+48.0;}
 x=vec2(cursor,1008);
 if(showX){col=mix(col,INK,line(length(p-x)-19.0,1.4));col=mix(col,INK,chromeKey(p,x,88u));col=mix(col,INK,focusText(p,x+vec2(35,-float(F_ADDSMALL.w)*.5),F_ADDSMALL,1));cursor+=35.0+float(F_ADDSMALL.z)+48.0;}
 if(appSelected&&c.transition.y==0.0){vec2 key=vec2(shortcut!=0u?cursor:F_REMOVE_KEY.x,F_REMOVE_KEY.y);col=mix(col,INK,line(length(p-key)-19.0,1.4));col=mix(col,INK,focusText(p,key-vec2(F_Y.zw)*.5,F_Y,1));col=mix(col,INK,appSettingsText(p,key+vec2(30,-13),shortcut==0u?0u:9u,.7));}
}

// Select bitmap rows explicitly instead of indexing a constant local array.
uint iz2GithubRow(int y){
 switch(y){
  case 1:return 0x00ff00u; case 2:return 0x03ffc0u; case 3:return 0x07ffe0u;
  case 4:return 0x0ffff0u; case 5:return 0x1ffff8u; case 6:return 0x3cff3cu;
  case 7:return 0x3c003cu; case 8:case 9:case 10:case 14:return 0x7c003eu;
  case 11:case 12:return 0xf8001fu; case 13:return 0xfc003fu;
  case 15:return 0x7e007eu; case 16:return 0x7f00feu; case 17:return 0x3fc3ccu;
  case 18:return 0x3f819cu; case 19:return 0x1f8038u; case 20:return 0x0f8070u;
  case 21:return 0x0781e0u; case 22:return 0x0381c0u; default:return 0u;
 }
}
float iz2GithubPixel(ivec2 p){
 if(any(lessThan(p,ivec2(0)))||any(greaterThanEqual(p,ivec2(24))))return 0.0;
 return float((iz2GithubRow(p.y)>>uint(p.x))&1u);
}
float iz2GithubMark(vec2 p){
 // Bilinear coverage keeps the 24-pixel mark legible at its 23-pixel size.
 vec2 q=p*(24.0/23.0)-.5;ivec2 at=ivec2(floor(q));vec2 part=fract(q);
 return mix(mix(iz2GithubPixel(at),iz2GithubPixel(at+ivec2(1,0)),part.x),
            mix(iz2GithubPixel(at+ivec2(0,1)),iz2GithubPixel(at+ivec2(1,1)),part.x),part.y);
}
void iz2AuthorCredit(vec2 p,inout vec3 col){
 if(p.x<1250.0||p.x>1803.0||p.y<981.0||p.y>1031.0)return;
 // by IZMYSH (GitHub @byizmysh)
 const uint before[10]=uint[10](98u,121u,32u,73u,90u,77u,89u,83u,72u,32u);
 const uint profile[10]=uint[10](64u,98u,121u,105u,122u,109u,121u,115u,104u,41u);
 const float scale=1.00,markSize=23.0,gap=7.0;
 float width=loadAdvance(8)+(markSize+gap*2.0)/scale;
 for(uint i=0u;i<10u;i++)width+=loadAdvance(before[i]-32u);
 for(uint i=0u;i<10u;i++)width+=loadAdvance(profile[i]-32u);
 vec2 origin=vec2(1800.0-width*scale,993);
 vec2 glyphPoint=(p-origin)/scale;
 float cursor=0.0,ink=0.0;
 for(uint i=0u;i<10u;i++){
  uint glyph=before[i]-32u;
  ink=max(ink,loadProgressGlyph(glyphPoint-vec2(cursor,0),glyph,0u));
  cursor+=loadAdvance(glyph);
 }
 ink=max(ink,loadProgressGlyph(glyphPoint-vec2(cursor,0),8u,0u));
 cursor+=loadAdvance(8);
 vec2 markOrigin=origin+vec2(cursor*scale+gap,4.0);
 cursor+=(markSize+gap*2.0)/scale;
 for(uint i=0u;i<10u;i++){
  uint glyph=profile[i]-32u;
  ink=max(ink,loadProgressGlyph(glyphPoint-vec2(cursor,0),glyph,0u));
  cursor+=loadAdvance(glyph);
 }
 // The GitHub mark uses the same Primer Octicons artwork as IZ2S Cheese.
 ink=max(ink,iz2GithubMark(p-markOrigin));
 col=mix(col,mix(MUTED,INK,.63),ink);
}
