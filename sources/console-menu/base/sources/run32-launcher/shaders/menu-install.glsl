// Common picker dialog. Menu scratch: index=784, choice=788, target=792,
// availability=796 (low 16 SD, high 16 session). No host request on open.
bool menuInstallAllowed(uint index,uint target){
 if(index>=16u)return false;
 if(c.atlas[(0x700d7cu-1024u)/4u]==1u)return target==2u;
 return (c.game.w&(1u<<(index+(target==1u?16u:0u))))!=0u;
}
#ifndef HB_READONLY
bool menuLaunchErrorInput(uint pressed){
 if(c.state.w==0u)return false;
 c.transition=vec4(0);c.reserved.y=0u;c.reserved.z=0u;
 bool down=libraryDown();
 if((pressed&(HB_A|HB_B|HB_X))!=0u||
    (down&&c.library.w==0u&&insideKey(hbTouch(0u)*1.5,vec2(960,645),vec2(220,48))))c.state.w=0u;
 c.library.w=uint(down);
 hbEndFrame();return true;
}
void menuInstallOpen(uint index){c.game.x=index+1u;c.game.y=menuInstallAllowed(index,2u)?2u:1u;c.game.z=0u;}
bool menuInstallInput(uint pressed){
 if(c.piece.x==0||c.game.x==0u)return false;
 uint index=c.game.x-1u;bool touching=hbTouchCount()>0u&&(c.touch[6]&2u)==0u;
 vec2 p=touching?hbTouch(0u)*1.5:vec2(0);bool tap=touching&&c.library.w==0u;
 if((pressed&(HB_B|HB_MINUS|HB_X))!=0u){c.game.x=0u;c.game.z=0u;}
 else{
  c.motion.w=max(0.0,c.motion.w-FOCUS_DT);vec2 stick=hbStick(false);
  if((pressed&(HB_LEFT|HB_RIGHT|HB_UP|HB_DOWN))!=0u||(max(abs(stick.x),abs(stick.y))>.55&&c.motion.w<=0.0)){
   uint next=c.game.y==2u?1u:2u;if(menuInstallAllowed(index,next))c.game.y=next;c.motion.w=.18;
  }
  if(tap&&p.y>=490.0&&p.y<=650.0){uint next=p.x>=590.0&&p.x<960.0?2u:p.x>=960.0&&p.x<=1330.0?1u:0u;if(next!=0u&&menuInstallAllowed(index,next))c.game.y=next;}
  bool cancel=tap&&all(lessThanEqual(abs(p-vec2(1210,723)),vec2(120,26)));
  bool confirm=(pressed&HB_A)!=0u||(tap&&all(lessThanEqual(abs(p-vec2(740,723)),vec2(150,26))));
  if(cancel){c.game.x=0u;c.game.z=0u;}
  else if(confirm&&menuInstallAllowed(index,c.game.y)){c.game.z=c.game.y;c.piece.z=c.piece.z>=0x7ffffffe?1:c.piece.z+1;c.piece.w=int(index+1u);c.bagMeta.y=1u;c.game.x=0u;}
 }
 c.library.w=touching?1u:0u;c.bag[7]=1u;hbEndFrame();return true;
}
#else
vec3 menuSourceHint(vec2 p,vec3 col,vec2 origin,float scale){
 uint source=c.atlas[(0x700d7cu-1024u)/4u];
 vec2 local=(p-origin)/scale;
 if(source<3u||source>4u||c.piece.x!=0||any(lessThan(local,vec2(0)))||local.x>=216.0||local.y>=32.0)return col;
 // ZR  MIXED / ZR  SD CARD
 const uint sd[11]=uint[11](90u,82u,32u,83u,68u,32u,67u,65u,82u,68u,32u);
 const uint mixed[11]=uint[11](90u,82u,32u,77u,73u,88u,69u,68u,32u,32u,32u);
 uint index=uint(local.x/19.0);
 if(index>=11u)return col;
 float ink=focusAscii(local,vec2(float(index)*19.0,0),source==3u?mixed[index]:sd[index]);
 return mix(col,MUTED,ink);
}
// Reuse the existing proportional glyphs and their measured advances.
vec3 menuStorageDraw(vec2 p,vec3 col,vec2 origin,uint base){
 bool sd=c.atlas[base+25628u]==0x44534453u;
 uint source=c.atlas[(0x700d7cu-1024u)/4u];
 if(!sd&&source!=0u&&source!=2u&&source!=4u)return col;
 bool needsPc=sd&&c.atlas[base+25629u]==2u;
 const uint card[5]=uint[5](83u,68u,32u,80u,67u);
 const uint ram[5]=uint[5](82u,65u,77u,32u,32u);
 uint count=needsPc?5u:sd?2u:3u;float width=0.0;
 for(uint i=0u;i<count;i++)width+=loadAdvance((sd?card[i]:ram[i])-32u)*.65;
 float edge=box(p,origin+vec2((width+12.0)*.5,12),vec2((width+12.0)*.5,12),5);if(edge>1.0)return col;
 col=mix(col,vec3(.025,.04,.065),fill(edge)*.94);vec2 q=(p-origin-vec2(6,1))/.65;float cursor=0.0,mask=0.0;
 for(uint i=0u;i<count;i++){uint glyph=(sd?card[i]:ram[i])-32u;mask=max(mask,loadProgressGlyph(q-vec2(cursor,0),glyph,0u));cursor+=loadAdvance(glyph);}
 return mix(col,sd?BLUE:INK,mask);
}
uint installChar(uint i){
 return clamp(c.atlas[0xf9300u/4u+min(i,606u)],32u,127u);
}
uvec2 installRange(uint which){
 uint base=0xf9d00u/4u+min(which,21u)*2u;
 return uvec2(c.atlas[base],min(c.atlas[base+1u],64u));
}
uint installWeight(uint which){return which==0u||which==1u||which==3u?0u:1u;}
float installTextWidth(uint which){uvec2 t=installRange(which);uint weight=installWeight(which);float width=0.0;for(uint i=0u;i<t.y;i++)width+=loadAdvance(weight*96u+installChar(t.x+i)-32u);return width;}
float installText(vec2 p,vec2 origin,uint which,float scale){
 uvec2 t=installRange(which);uint weight=installWeight(which);vec2 q=(p-origin)/scale;if(q.x<0.0||q.y<0.0||q.y>=32.0)return 0.0;
 float cursor=0.0,mask=0.0;for(uint i=0u;i<t.y;i++){if(cursor>q.x+1.0)break;uint glyph=installChar(t.x+i)-32u;if(q.x<=cursor+32.0)mask=max(mask,loadProgressGlyph(q-vec2(cursor,0),glyph,weight));cursor+=loadAdvance(weight*96u+glyph);}return mask;
}
float installPortraitPixel(ivec2 q,uint base){if(any(lessThan(q,ivec2(0)))||q.x>=int(c.atlas[base+25625u])||q.y>=int(c.atlas[base+25626u]))return 0.0;uint n=uint(q.y)*512u+uint(q.x);return float((c.atlas[base+30720u+(n>>4u)]>>((n&15u)*2u))&3u)/3.0;}
float installAppName(vec2 p,vec2 origin,uint base,float scale,bool portrait){if(!portrait)return focusLabel(p,origin,base,scale);vec2 q=(p-origin)/scale;ivec2 at=ivec2(floor(q));vec2 f=fract(q);return mix(mix(installPortraitPixel(at,base),installPortraitPixel(at+ivec2(1,0),base),f.x),mix(installPortraitPixel(at+ivec2(0,1),base),installPortraitPixel(at+ivec2(1),base),f.x),f.y);}
vec3 menuInstallDraw(vec2 p,vec3 col){
 if(c.piece.x==0||c.game.x==0u)return col;
 uint index=min(c.game.x-1u,15u),base=slotBase(16u+index);bool portrait=c.atlas[base+25624u]==0x50534356u;vec3 accent=highlight(),pane=vec3(.091,.133,.216),field=NIGHT,ink=portrait?vec3(.96,.98,1):INK,muted=portrait?vec3(.65,.78,.96):MUTED;col*=.20;
 float shadow=box(p,vec2(960,551),vec2(424,243),26);col=mix(col,vec3(0),fill(shadow)*.5);
 float panel=box(p,vec2(960,540),vec2(420,240),32);col=mix(col,pane,fill(panel));col=mix(col,accent,line(panel,.65)*.45);
 col=mix(col,ink,installText(p,vec2(590,332),0u,1.2));vec4 icon=focusIcon(p,vec2(625,424),base,64);col=mix(col,icon.rgb,icon.a);
 if(!portrait)libTitle(p,col,base,vec2(692,424),620.,ROW_EM,true,SNOW);else {float width=float(c.atlas[base+25625u]);col=mix(col,ink,installAppName(p,vec2(685,414),base,min(1.0,630.0/max(1.0,width)),portrait));}
 for(uint i=0u;i<2u;i++){uint target=i==0u?2u:1u;vec2 center=vec2(i==0u?775:1145,570);bool enabled=menuInstallAllowed(index,target),selected=enabled&&c.game.y==target;float card=box(p,center,vec2(174,80),15);col=mix(col,selected?mix(field,accent,.13):field,fill(card));col=mix(col,selected?accent:muted,line(card,selected?1.2:.6)*(enabled?1.0:.3));
  col=mix(col,enabled?ink:muted*.45,installText(p,center+vec2(-145,-30),i==0u?1u:3u,1));col=mix(col,enabled?muted:muted*.45,installText(p,center+vec2(-145,24),!enabled?5u:i==0u?(c.atlas[base+25629u]==2u?4u:2u):4u,.90));
 }
 col=mix(col,accent,installText(p,vec2(740.0-installTextWidth(6u)*.5,703),6u,1));col=mix(col,muted,installText(p,vec2(1210.0-installTextWidth(7u)*.5,703),7u,1));return col;
}
vec3 menuLaunchErrorDraw(vec2 p,vec3 col){
 if(c.state.w==0u)return col;
 col*=.2;float pane=box(p,vec2(960,540),vec2(420,170),24);col=mix(col,vec3(.091,.133,.216),fill(pane));col=mix(col,FAINT,line(pane,.8)*.4);
 if(c.state.w==12u){
  tag(p,U_SPLITRUNTIME,vec2(600,438),1.25,0.,SNOW);
  tag(p,U_SPLITREASON,vec2(600,511),1.,0.,vec3(1,.78,.56));
  tag(p,U_SPLITHELP,vec2(600,562),1.,0.,FAINT);
  tag(p,U_BACK,vec2(960,645),1.,.5,SNOW);
  flushTag(col);return col;
 }
 col=mix(col,INK,installText(p,vec2(600,405),8u,1.2));uint message=c.state.w>=5u&&c.state.w<=11u?14u+c.state.w-5u:c.state.w==2u?9u:c.state.w==3u?12u:c.state.w==4u?13u:10u;float scale=min(1.0,700.0/max(1.0,installTextWidth(message)));col=mix(col,MUTED,installText(p,vec2(600,505),message,scale));
 if(c.state.w>=5u&&c.state.w<=11u)col=mix(col,MUTED,installText(p,vec2(600,560),21u,.8));
 col=mix(col,highlight(),installText(p,vec2(960.0-installTextWidth(11u)*.5,625),11u,1));return col;
}
#endif
