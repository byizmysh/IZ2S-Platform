#include "load-progress-type.glsl"
float loadProgressGlyph(vec2 q,uint glyph,uint weight){
 q.x+=float(LOAD_GLYPH_X);
 uint first=(uint(LOAD_GLYPH_Y)+weight*96u+(glyph/32u)*32u)*1024u+(glyph%32u)*32u;
 return packedCoverage(q,ivec2(32),98304u,first,1024u,2u);
}
float loadProgressText(vec2 p,vec2 origin,uint row,float available){
 if(p.y<origin.y||p.y>=origin.y+32.0||p.x<origin.x||p.x>=origin.x+available)return 0.0;
 uint weight=row==0u?0u:1u,base=LOAD_PROGRESS+16u+row*64u;float width=0.0;
 for(uint i=0u;i<64u;i++){uint ch=c.atlas[base+i];if(ch==0u)break;uint glyph=clamp(ch,32u,127u)-32u;width+=LOAD_ADVANCE[weight*96u+glyph];}
 vec2 q=p-origin;float cursor=0.0,mask=0.0;
 uint dot=14u;float ellipsis=3.0*LOAD_ADVANCE[weight*96u+dot];bool overflow=width>available;
 float limit=overflow?available-ellipsis:available;
 for(uint i=0u;i<64u;i++){
  uint ch=c.atlas[base+i];if(ch==0u||cursor>q.x)break;
  uint glyph=clamp(ch,32u,127u)-32u;float advance=LOAD_ADVANCE[weight*96u+glyph];
  if(overflow&&cursor+advance>limit){
   for(uint n=0u;n<3u;n++)mask=max(mask,loadProgressGlyph(q-vec2(cursor+float(n)*LOAD_ADVANCE[weight*96u+dot],0),dot,weight));
   break;
  }
  if(q.x>=cursor-1.0&&q.x<=cursor+32.0)mask=max(mask,loadProgressGlyph(q-vec2(cursor,0),glyph,weight));
  cursor+=advance;
 }
 return mask;
}
void loadProgressDraw(vec2 p,inout vec3 col,vec2 origin,vec2 size){
 if(!loadProgressVisible()||any(lessThan(p,origin-vec2(2)))||any(greaterThan(p,origin+size+vec2(2))))return;
 uint phase=c.atlas[LOAD_PROGRESS+2u],percent=c.atlas[LOAD_PROGRESS+3u];vec3 accent=phase==7u?vec3(1,.38,.32):BLUE;
 vec2 center=origin+size*.5;float d=box(p,center,size*.5,12);
 col=mix(col,vec3(.035,.055,.06),fill(d)*.98);col=mix(col,accent,line(d,.7)*.6);
 col=mix(col,INK,loadProgressText(p,origin+vec2(18,8),0u,size.x-36.0));
 col=mix(col,MUTED,loadProgressText(p,origin+vec2(18,40),1u,size.x-36.0));
 col=mix(col,INK,loadProgressText(p,origin+vec2(18,72),2u,size.x-36.0));
 float width=size.x-36.0;vec2 track=origin+vec2(18+width*.5,size.y-16.0);
 col=mix(col,vec3(.19,.24,.23),fill(box(p,track,vec2(width*.5,3),3)));
 if(percent<=100u&&percent>0u){float bar=width*float(percent)/100.0;col=mix(col,accent,fill(box(p,origin+vec2(18+bar*.5,size.y-16.0),vec2(bar*.5,3),3)));}
 else if(percent>100u){for(int i=0;i<3;i++)col=mix(col,accent,fill(length(p-(origin+vec2(24+float(i)*14.0,size.y-16.0)))-2.0));}
}
