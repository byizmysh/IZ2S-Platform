const uint WORDS=0x121000u/4u;
const vec3 SNOW=vec3(.95,.97,1),FAINT=vec3(.7,.77,.88),NIGHT=vec3(.046,.072,.135);
float tagWidth(uint id){return float(min(1024u,c.atlas[WORDS+2u*min(id,U_COUNT-1u)+1u]&4095u));}
uint runID=U_COUNT;
vec2 runPoint=vec2(0);
vec3 runInk=vec3(0);
void tag(vec2 p,uint id,vec2 origin,float scale,float align,vec3 ink){
 if(id>=U_COUNT||abs(p.y-origin.y)>20.*scale)return;
 float w=tagWidth(id);
 vec2 q=(p-origin)/scale+vec2(w*align,20);
 if(q.x>=0.&&q.x<w){runID=id;runPoint=q-.5;runInk=ink;}
}
float tagAlpha(){
 if(runID>=U_COUNT)return 0.;
 uint pos=c.atlas[WORDS+2u*runID],meta=c.atlas[WORDS+2u*runID+1u];
 runID=U_COUNT;
 uint w=meta&4095u,h=(meta>>18u)&63u,top=(meta>>12u)&63u;
 uint bits=(meta&(1u<<24u))!=0u?4u:2u,step=32u/bits,stride=(w+step-1u)&~(step-1u);
 if(pos<2u*U_COUNT||w>1024u||top+h>40u||pos>0x4f000u/4u-h*stride/step)return 0.;
 return packedCoverage(runPoint-vec2(0,top),ivec2(w,h),WORDS+pos,0u,stride,bits);
}
void flushTag(inout vec3 col){
 if(runID<U_COUNT){
  float keyEnd=float(c.atlas[WORDS+2u*runID+1u]>>25u)*2.;
  vec3 ink=runInk;
  if(runPoint.x<keyEnd&&all(equal(ink,SNOW)))ink=highlight();
  float coverage=tagAlpha();
  col=mix(col,ink,coverage);
 }
}
void panelBox(vec2 p,inout vec3 col,vec2 at,vec2 bounds,float radius,bool lit){
 float d=box(p,at,bounds,radius);
 col=mix(col,lit?mix(vec3(.084,.13,.21),highlight(),.092):vec3(.091,.133,.216),fill(d));
 col=mix(col,lit?highlight():vec3(.57,.68,.86),line(d,lit?1.55:.85)*(lit?.9:.23));
}
void arrowMark(vec2 p,inout vec3 col,vec2 at,float dir,vec3 ink){
 vec2 q=(p-at)*vec2(dir,1);
 col=mix(col,ink,fill(stroke(vec2(q.x,abs(q.y)),vec2(-4.5,10),vec2(5,0))-1.8));
}
uint ftpStatus(){
 return iz2NetworkAvailable()?c.atlas[CORE_GRID+3u]:3u;
}
void personalText(vec2 p,inout vec3 col,vec2 at,uint row,float scale,vec3 ink){
 vec2 q=(p-at)/scale+vec2(-.5,8.5);
 col=mix(col,ink,packedCoverage(q,ivec2(512,32),0x1b8000u/4u+min(row,7u)*1024u,0u,512u,2u));
}
void libHead(vec2 p,inout vec3 col){
 if(p.x<159.&&p.y<130.)col=mix(col,highlight(),mouse((p-vec2(66,49))/.45,0.));
 tag(p,U_BRAND,vec2(158,79),1.34,0.,SNOW);
 tag(p,U_VERSION,vec2(289,82),.89,0.,FAINT);
 if(pairing()||c.piece.x!=0)tag(p,pairing()?U_SPLIT:U_COLLECTION,vec2(960,80),1.11,.5,SNOW);
 else{
  if(abs(p.y-80.)<46.&&abs(p.x-973.)<501.){
   float rail=box(p,vec2(973,80),vec2(495,42),42.);
   col=mix(col,NIGHT,.72*fill(rail));
   col=mix(col,FAINT,.24*line(rail,.85));
   for(uint i=0u;i<4u;i++){
    if(i==1u)continue;
    vec2 center=vec2(tabX(i),80);
    if(abs(p.x-center.x)>tabRadius(i)+2.)continue;
    bool chosen=toolsMode()==0u&&opt(32u)!=1u&&i==c.rows[0];
    if(chosen){
     float d=box(p,center,vec2(tabRadius(i),34),34.);
     col=mix(col,highlight(),fill(d));
    }
    vec3 ink=chosen?NIGHT:vec3(.84,.88,.95);
    float w=tagWidth(U_ALL+i);
    tag(p,i==0u?U_NAVALL:i==2u?U_NAVPAD:U_NAVAPPS,center-vec2(.5*w+6.,0),.88,.5,ink);
    tag(p,U_ALL+i,center+vec2(23.5,0),1.,.5,ink);
   }
  }
  if(abs(p.y-80.)<42.&&abs(p.x-1332.)<114.){
   bool chosen=toolsMode()!=0u;
   if(chosen)col=mix(col,highlight(),fill(box(p,vec2(1332,80),vec2(113,34),34.)));
   vec3 toolInk=chosen?NIGHT:highlight();
   vec2 a=p-vec2(1286,80);
   col=mix(col,toolInk,line(length(a)-13.,1.6));
   col=mix(col,toolInk,fill(min(box(a,vec2(0),vec2(7,1.3),1.),box(a,vec2(0),vec2(1.3,7),1.))));
   tag(p,U_TOOLS,vec2(1349,80),1.,.5,chosen?NIGHT:SNOW);
  }
  vec2 clockQ=p-vec2(420,80);
  vec3 clockInk=toolsMode()==0u&&opt(32u)==1u?highlight():SNOW;
  col=mix(col,clockInk,.1*fill(length(clockQ)-34.));
  col=mix(col,clockInk,line(length(clockQ)-17.,1.65));
  col=mix(col,clockInk,fill(min(stroke(clockQ,vec2(0),vec2(0,-10)),stroke(clockQ,vec2(0),vec2(8,5)))-1.8));
  vec2 q=p-vec2(1526,80);
  col=mix(col,SNOW,.08*fill(length(q)-37.));
  tag(p,U_LENS,vec2(1526,80),.97,.5,SNOW);
  if(c.rows[2]>0u)col=mix(col,highlight(),fill(length(q-vec2(26,-22))-7.));
 }
 uint ftp=ftpStatus();
 tag(p,U_SIGNAL,vec2(1610,79),1.,.5,ftp==1u?highlight():ftp==2u?vec3(1,.65,.51):FAINT);
 uint t=c.atlas[IZ2_CLOCK+1u];bool valid=c.atlas[IZ2_CLOCK]==IZ2_CLOCK_MAGIC&&t<1440u;
 if(p.x>=1650.&&p.x<1760.){
  uint i=uint((p.x-1650.)/22.);
  uint digit=i==0u?t/600u:i==1u?(t/60u)%10u:i==3u?(t/10u)%6u:t%10u;
  tag(p,U_CHR32+(i==2u?26u:valid?16u+digit:13u),vec2(1661.+float(i)*22.,80),1.07,.5,SNOW);
 }
 iz2BatteryDraw(p,col);
}
// Constant reading speed with short acceleration ramps and a pause at each end.
float titleTravel(float extra){
 const float ramp=.32,hold=1.25;
 float travel=max(.95,extra/84.+ramp);
 float halfCycle=hold+travel;
 float t=clamp(halfCycle-abs(mod(max(0.,uintBitsToFloat(c.atlas[TITLE_TIME])-.5*hold),2.*halfCycle)-halfCycle)-.5*hold,0.,travel);
 float edge=min(t,travel-t);
 float moved=edge<ramp?.5*edge*edge/ramp:edge-.5*ramp;
 float fraction=moved/(travel-ramp);
 return extra*(t>.5*travel?1.-fraction:fraction);
}
const float TITLE_EM=64.,ROW_EM=34.;
void drawTitleMask(vec2 d,inout vec3 col,uint base,uint stride,uint bits,uint w,uint h,uint logical,float z,float maxWidth,bool scroll,vec3 ink){
 float width=float(logical)*z;
 float extra=max(0.,width-maxWidth);
 float offset=0.,opacity=1.;
 if(extra>0.){
  if(scroll&&opt(3u)==0u)offset=titleTravel(extra);
  opacity=smoothstep(0.,min(30.,offset+1.),d.x)*smoothstep(0.,min(30.,extra-offset+1.),maxWidth-d.x);
 }
 vec2 q=vec2((d.x+offset)*float(w)/width,d.y/z+.5*float(h))-.5;
 if(q.x< -1.||q.y< -1.||q.x>float(w)||q.y>float(h))return;
 float alpha=packedCoverage(q,ivec2(w,h),base,0u,stride,bits);
 col=mix(col,ink,alpha*opacity);
}
void libTitle(vec2 p,inout vec3 col,uint b,vec2 at,float maxWidth,float em,bool scroll,vec3 ink){
 vec2 d=p-at;
 if(d.x<0.||d.x>=maxWidth||abs(d.y)>em*.75)return;
 uint format=c.atlas[b+25607u];
 bool fixedEm=format==0x35495a48u,preview=fixedEm&&c.atlas[b+25606u]==64u;
 bool sharp=format==0x34495a48u;
 uint stride=fixedEm&&!preview?1408u:sharp?1024u:512u;
 uint logical=min(c.atlas[b+25605u],fixedEm?8192u:stride);
 uint w=min(logical,stride),h=min(c.atlas[b+25606u],fixedEm?(preview?64u:80u):sharp?104u:192u);
 bool big=w>0u&&h>0u;
 if(!big){w=min(c.atlas[b+25600u],512u);h=min(c.atlas[b+25601u],128u);logical=w;stride=512u;sharp=false;fixedEm=false;}
 if(w==0u||h==0u)return;
 float z=fixedEm?em/(preview?50.:64.):sharp?em/92.:min(1.7,em/float(h));
 bool wide=stride>512u;
 drawTitleMask(d,col,b+(wide?8192u:big?26624u:0u),stride,wide?4u:big?2u:8u,w,h,logical,z,maxWidth,scroll,ink);
}
void cardCaption(vec2 p,inout vec3 col,uint b,vec2 at,vec3 ink){
 // Captions have their own native raster. Both lines share a fixed baseline.
 uint w=min(512u,c.atlas[b+25600u]),h=min(128u,c.atlas[b+25601u]);
 float scale=c.atlas[b+25632u]==0x32465454u?1.:min(1.,min(218./float(max(1u,w)),59./float(max(1u,h))));
 vec2 q=(p-at)/scale+vec2(float(w)*.5,0)-.5;
 if(q.x>=-1.&&q.y>=-1.&&q.x<float(w)&&q.y<float(h))
  col=mix(col,ink,packedCoverage(q,ivec2(w,h),b,0u,512u,8u));
}
void libCover(vec2 p,inout vec3 col,uint b,vec2 center,float size,bool selected,bool dim){
 vec2 q=p-center;
 if(any(greaterThan(abs(q),vec2(size+23.))))return;
 float d=box(p,center,vec2(size),size*.19);
 if(selected){
  col=mix(col,highlight(),.18*(1.-smoothstep(4.,22.,d)));
  col=mix(col,highlight(),line(d-8.,3.));
 }
 uint ch=c.atlas[b+25608u]&255u;
 vec3 bg=mix(vec3(.12,.22,.46),vec3(.16,.42,.46),float(ch%9u)/9.)*(1.-.23*q.y/size);
 uint style=c.piece.x!=0?0u:c.atlas[b+25642u];
 bool editing=opt(30u)==2u&&(c.rows[15]&0x80000000u)!=0u&&b==slotBase((c.rows[15]&255u)-1u);
 if(editing)style=opt(29u);
 uint initialCode=editing?opt(56u):(c.atlas[b+25643u]&255u);
 if(initialCode>=33u&&initialCode<=126u)ch=initialCode;
 bool plain=opt(33u)!=0u||style!=0u;
 if(style>0u&&opt(33u)==0u){
  vec3 color=style==1u?vec3(.06,.54,.98):style==2u?vec3(.10,.65,.43):vec3(.97,.36,.21);
  bg=color*(.77-.25*q.y/size+.13*q.x/size);
  bg=mix(bg,SNOW,.1*fill(abs(length(q+vec2(size*.82,-size*.55))-size*.85)-size*.18));
 }
 vec4 icon=plain?vec4(0):focusIcon(p,center,b,size*2.);
 if(plain||icon.a<.01&&c.atlas[b+16384u+48u*96u+48u]==0u){
  float initial=focusAscii(q*26./size,vec2(-8,-16),ch>=97u&&ch<=122u?ch-32u:ch);
  bg=mix(bg,SNOW,initial*.83);
 }
 vec3 ink=mix(bg,icon.rgb,icon.a);
 if(dim)ink=mix(NIGHT,vec3(dot(ink,vec3(.30,.57,.13))),.43);
 col=mix(col,ink,fill(d));
 col=mix(col,SNOW,line(d,.8)*.25);
 if(isFavorite(b)&&size>=80.&&c.piece.x==0){
  vec2 mark=center+vec2(size-28.,28.-size);
  col=mix(col,NIGHT,fill(length(p-mark)-21.)*.93);
  tag(p,U_STAR,mark,1.,.5,highlight());
 }
}
void libButtons(vec2 p,inout vec3 col,uint status){
 for(int i=0;i<2;i++){
  vec2 center=actionCenter(i==1);
  float d=box(p,center,vec2(i==1?158:118,42),31.);
  col=mix(col,i==0?(status==4u?FAINT:highlight()):vec3(.135,.18,.27),fill(d));
  if(i==1){
   col=mix(col,highlight(),.055*fill(d)+.47*line(d,1.1));
  }else if(status!=4u){
   col=mix(col,highlight(),.10*(1.-smoothstep(0.,17.,abs(d))));
  }
  tag(p,i==1?U_MANAGE:status==4u?U_MISSING:status>=3u?U_BRPLAY:status!=0u?U_PLAY:U_OPEN,center,1.075,.5,i==0?NIGHT:SNOW);
 }
}
uint libPlatform(uint b){uint v=c.atlas[b+25636u];return v==1u?U_S1:v==2u?U_S2:U_BR;}
// BreRun palette and one fixed rhythm for all library detail cards.
const vec3 LIST_TEAL=vec3(140,232,215)/255.,LIST_GOLD=vec3(255,206,136)/255.;
const vec3 LIST_TEXT=vec3(244,247,252)/255.,LIST_MUTED=vec3(177,190,209)/255.;
const float LIST_PITCH=36., LIST_MID=563.;
float listFirst(int lines){return LIST_MID-.5*float(lines-1)*LIST_PITCH;}
void libBreRunDetails(vec2 p,inout vec3 col,uint b){
 const uint plate=0x170000u/4u, rowWords=864u*40u/8u;
 if(p.x<921.||p.x>1787.)return;
 if(p.y<293.){
  uint width=min(16384u,c.atlas[plate]);
  vec2 d=p-vec2(1100,252);
  if(width!=0u&&d.x>=0.&&d.x<686.&&abs(d.y)<=40.)
   drawTitleMask(d,col,plate+12u*rowWords,1536u,4u,min(width,1536u),80u,width,TITLE_EM/64.,686.,true,SNOW);
  return;
 }
 int count=clamp(int(opt(22u)),2,12);
 float first=listFirst(count-2);
 int row=p.y<378.?1:2+int(floor((p.y-first)/LIST_PITCH+.5));
 if(row<1||row>=count||(row==1&&p.y>=378.))return;
 float y=row==1?319.:first+float(row-2)*LIST_PITCH;
 if(abs(p.y-y)>18.)return;
 uint role=c.atlas[plate+uint(row)];
 vec3 tint=LIST_MUTED;
 if(role==1u)tint=c.atlas[b+25636u]==1u?vec3(255,183,189)/255.:vec3(179,220,255)/255.;
 if((role==2u&&p.x<1356.)||role==3u||role==5u)tint=LIST_TEAL;
 if(role==4u)tint=LIST_TEXT;
 if(role==6u){
  tint=LIST_GOLD;
  col=mix(col,vec3(60,48,43)/255.,fill(box(p,vec2(1354,y),vec2(432,17),9.)));
 }
 float ink=packedCoverage(p-vec2(922.,y-20.)-vec2(.5),ivec2(864,40),
                          plate,uint(row)*864u*40u,864u,4u);
 col=mix(col,tint,ink);
}
void libHero(vec2 p,inout vec3 col,uint slot,uint b){
 bool game=c.atlas[b+25634u]!=0u;
 if(viewMode()==2u){
  panelBox(p,col,vec2(1354,543),vec2(480,360),30.,false);
  libCover(p,col,b,vec2(994,282),72.,false,false);
  float rule=p.y<562.?378.:748.;
  col=mix(col,FAINT,fill(box(p,vec2(1354,rule),vec2(432,1),1.))*.26);
  if(game&&opt(21u)==slot+1u){
   libBreRunDetails(p,col,b);
   libButtons(p,col,c.atlas[b+25634u]);
   return;
  }
  libTitle(p,col,b,vec2(1100,252),686.,TITLE_EM,true,SNOW);
  tag(p,game?U_GAME:U_APP,vec2(1106,319),.90,0.,highlight());
  col=iz2AppVersion(p,col,slot,vec2(1360,319));
  for(uint i=0u;i<4u;i++){
   float y=listFirst(4)+float(i)*LIST_PITCH;
   uint name=i==0u?U_FORMAT:i==1u?(game?U_VIA:U_WHERE):i==2u?U_LIST_SPLIT:U_LIST_SAVED;
   bool nro=c.atlas[b+25637u]!=0u;
   uint value=i==0u?(game?U_GAME:nro?U_LIST_NRO:U_LIST_IZA):i==1u?(game?libPlatform(b):c.atlas[b+25637u]==1u?U_PATH:U_MODULES):i==2u?(c.atlas[b+25635u]!=0u?U_LIST_BLOCKED:U_LIST_SUPPORTED):isFavorite(b)?U_LIST_ON:U_LIST_OFF;
   tag(p,name,vec2(1080,y),1.,0.,LIST_MUTED);
   tag(p,value,vec2(1628,y),1.,1.,i==0u||(i==3u&&isFavorite(b))?LIST_TEAL:LIST_TEXT);
  }
 }else{
  bool grid=viewMode()==1u;
  if(!grid){
   tag(p,game?U_GAME:U_APP,vec2(66,221),1.07,0.,highlight());
   if(isFavorite(b))tag(p,U_STARRED,vec2(game?255:340,221),1.,0.,FAINT);
  }
  libTitle(p,col,b,vec2(62,grid?171:315),grid?1138.:1790.,TITLE_EM,true,SNOW);
  uint info=game?libPlatform(b):c.atlas[b+25637u]!=0u?U_NRO:U_IZA;
  uint status=c.atlas[b+25634u];
  if(status>=3u)info=status==4u?U_MISSING:U_REFRESH;
  float y=grid?232.:408.;
  tag(p,info,vec2(68,y),1.,0.,FAINT);
  col=iz2AppVersion(p,col,slot,vec2(88.+tagWidth(info),y));
 }
 libButtons(p,col,c.atlas[b+25634u]);
}
void libSplit(vec2 p,inout vec3 col,uint b){
 bool second=c.atlas[LIB_SPLIT]==3u,confirm=opt(13u)!=0u;
 tag(p,confirm?U_READY:second?U_SECOND:U_FIRST,vec2(77,205),1.85,0.,SNOW);
 for(int i=0;i<2;i++){
  vec2 ctr=vec2(510+900*i,357);
  bool filled=i==0?second:confirm;
  panelBox(p,col,ctr,vec2(431,85),23.,!confirm&&(i==1)==second);
  uint source=i==0?slotBase(15u):b;
  if(filled)libCover(p,col,source,ctr-vec2(341,0),55.,false,false);
  else col=mix(col,highlight(),focusPlus(p,ctr-vec2(360,0),15.));
  tag(p,i==0?U_LEFT:U_RIGHT,ctr+vec2(-253,filled?-26:0),1.,0.,FAINT);
  if(filled)libTitle(p,col,source,ctr+vec2(-253,21),646.,ROW_EM,true,SNOW);
 }
 if(confirm){
  for(uint i=0u;i<2u;i++){
   vec2 ctr=vec2(710.+500.*float(i),656);
   panelBox(p,col,ctr,vec2(224,90),21.,i==opt(14u));
   tag(p,i==0u?U_SPLIT:U_FLOAT,ctr,1.4,.5,i==opt(14u)?highlight():SNOW);
  }
 }else{
  uint reason=c.atlas[b+25634u]!=0u?U_BLOCKEDGAME:c.atlas[b+25635u]!=0u?U_BLOCKED:
      second&&c.atlas[b+25638u]==opt(15u)&&opt(15u)!=0u?U_DUPLICATE:U_SUPPORTED;
  tag(p,reason,vec2(76,890),1.04,0.,reason==U_SUPPORTED?highlight():vec3(1,.78,.56));
 }
}
void libDraw(vec2 p,inout vec3 col){
 bool picker=c.piece.x!=0,local=iz2LocalGrid();
 uint total=focusCount(picker),slot=min(14u,c.state.x),b=slotBase(slot);
 if(picker){
  uint packages=min(c.atlas[CORE_GRID+1u],64u);
  uint ix=min(c.atlas[CORE_GRID+2u],max(packages,1u)-1u);
  if(local)total=min(15u,packages-ix/15u*15u);
  slot=local?ix%15u:uint(clamp(c.piece.y,0,15));b=slotBase(16u+slot);
  if(total!=0u){
   libTitle(p,col,b,vec2(78,245),1490.,TITLE_EM,true,SNOW);
   col=mix(col,SNOW,focusCounter(p,vec2(1664,224),local?ix+1u:slot+1u,local?packages:total));
  }else if(c.atlas[CORE_LOCAL_ADD]==0x495a4c41u){
   for(uint i=0u;i<2u;i++)col=mix(col,i==0u?SNOW:FAINT,iz2LocalAddText(p,vec2(384,464.+80.*float(i)),i));
  }else tag(p,U_SDEMPTY,vec2(960,490),1.3,.5,FAINT);
 }else{
 if(total==0u){
  if(pairing()){
   tag(p,U_NONE,vec2(960,456),1.93,.5,SNOW);
   if(opt(20u)>1u)tag(p,U_BATCH,vec2(960,554),1.08,.5,FAINT);
   return;
  }
  uint reason=opt(32u)!=0u||c.rows[2]>0u?U_NONE:c.library.x==0u?U_EMPTY:U_NONE;
  tag(p,reason,vec2(960,456),1.93,.5,SNOW);
  if(opt(32u)!=0u&&c.rows[2]==0u){
   tag(p,opt(32u)==1u?U_RECENTEMPTY:U_MANAGE,vec2(960,554),1.04,.5,FAINT);return;
  }
  tag(p,reason==U_EMPTY?U_EMPTYTIP:U_RESET,vec2(960,554),1.08,.5,FAINT);return;
 }
 if(pairing())libSplit(p,col,b);else libHero(p,col,slot,b);
 if(pairing()&&opt(13u)!=0u)return;
 }
 uint start=picker?uint(max(0.,floor(c.flow.x))):localPage()*pageSize();
 uint count=picker?8u:pageSize();
 // Rectilinear layouts have a unique candidate for each pixel.
 {
  int index=picker?int(floor((p.x-74.5)/253.+c.flow.x))-int(start):
    viewMode()==2u?int(floor((p.y-171.)/118.)):
    viewMode()==1u?int(floor((p.x-85.)/350.))+(p.y>=596.?5:0):
    int(floor((p.x-62.)/256.));
  if(index<0||uint(index)>=count||start+uint(index)>=total)return;
  uint i=uint(index);
  vec2 ctr=picker?focusCardCenter(float(start+i)):tileCenter(i);bool list=!picker&&viewMode()==2u;
  if(picker&&!focusCardVisible(ctr))return;
  float radius=picker?106.:tileHalf();
  if(any(greaterThan(abs(p-ctr),list?vec2(364,58):vec2(radius+26.,radius+122.))))return;
  uint id=local?start+i:focusIndex(start+i),base=slotBase(id+(picker?16u:0u));
  bool chosen=id==slot,dim=pairing()&&(c.atlas[base+25635u]!=0u||(c.atlas[LIB_SPLIT]==3u&&opt(15u)!=0u&&opt(15u)==c.atlas[base+25638u]));
  if(list)panelBox(p,col,ctr,vec2(353,52),18.,chosen);
  float size=list?38.:radius+(chosen?4.*iz2Grow(id+(picker?16u:0u)):0.);
  libCover(p,col,base,ctr-(list?vec2(293,0):vec2(0)),size,chosen&&!list,dim);
  vec2 center=list?ctr-vec2(228,0):ctr+vec2(0,radius+47.);
  if(local)col=iz2StoreVersion(p-ctr-vec2(0,120),col,id);
  vec3 captionInk=chosen?highlight():dim?FAINT*.7:SNOW;
  if(list)libTitle(p,col,base,center,556.,ROW_EM,false,captionInk);
  else cardCaption(p,col,base,ctr+vec2(0,radius+(picker?36.:17.)),captionInk);
 }
}
void libFooter(vec2 p,inout vec3 col){
 col=mix(col,FAINT,fill(box(p,vec2(960,950),vec2(892,1),1.))*.24);
 if(p.y<965.)return;
 if(toolsMode()==1u){
  tag(p,U_OPEN,vec2(68,FOOT_Y),1.,0.,SNOW);
  tag(p,U_BACK,vec2(220,FOOT_Y),1.,0.,SNOW);
  tag(p,U_OPTIONS,vec2(360,FOOT_Y),1.,0.,SNOW);
  tag(p,U_SEARCH,vec2(579,FOOT_Y),1.,0.,SNOW);
  tag(p,U_SAVEHINT,vec2(1268,FOOT_Y),1.,0.,FAINT);
  return;
 }
 if(c.piece.x!=0){
  uint sel=min(14u,uint(max(c.piece.y,0)));
  bool blocked=iz2LocalGrid()&&(c.atlas[CORE_LOCAL_ADD+37350u]&(1u<<sel))!=0u;
  bool anyApps=iz2LocalGrid()?c.atlas[CORE_GRID+1u]!=0u:focusCount(true)>0u;
  tag(p,U_BACK,vec2(FOOT_BACK.x,FOOT_Y),1.,0.,SNOW);
  if(anyApps)tag(p,blocked?U_INSTALLED:U_INSTALL,vec2(FOOT_INSTALL.x,FOOT_Y),1.,0.,blocked?FAINT:highlight());
  return;
 }
 if(pairing()){
  tag(p,U_BACK,vec2(FOOT_BACK.x,FOOT_Y),1.,0.,SNOW);
  if(opt(13u)!=0u||(focusCount(false)>0u&&canPickSplit()))
   tag(p,opt(13u)!=0u?U_START:U_SELECT,vec2(FOOT_SELECT.x,FOOT_Y),1.,0.,highlight());
 }else{
  if((c.rows[0]==2u&&opt(32u)==0u)||opt(32u)==1u||(c.rows[0]==3u&&opt(62u)==0u)){
   if(opt(32u)!=1u)tag(p,U_KEYX,vec2(68,FOOT_Y),1.,0.,highlight());
   personalText(p,col,vec2(opt(32u)==1u?68:118,FOOT_Y),6u,1.15,highlight());
   if(opt(32u)!=0u)tag(p,U_BACK,vec2(510,FOOT_Y),1.,0.,SNOW);
   if(opt(32u)!=1u)tag(p,U_OPTIONS,vec2(708,FOOT_Y),1.,0.,SNOW);
   vec2 searchArea=c.rows[2]>0u?FOOT_CLEAR:FOOT_SEARCH;
   tag(p,c.rows[2]>0u?U_CLEAR:U_SEARCH,vec2(988,FOOT_Y),1.,0.,SNOW);
  }else{
  if(opt(55u)==0u)tag(p,U_ADD,vec2(FOOT_ADD.x,FOOT_Y),1.,0.,SNOW);
  tag(p,U_OPTIONS,vec2(FOOT_OPTIONS.x,FOOT_Y),1.,0.,SNOW);
  vec2 search=c.rows[2]>0u?FOOT_CLEAR:FOOT_SEARCH;
  tag(p,c.rows[2]>0u?U_CLEAR:U_SEARCH,vec2(search.x,FOOT_Y),1.,0.,SNOW);
 }
  if(opt(32u)!=1u)tag(p,U_SAVEHINT,vec2(1268,FOOT_Y),1.,0.,FAINT);
 }
 uint pages=(focusCount(false)+pageSize()-1u)/pageSize();
 bool many=opt(20u)>1u&&opt(38u)>0u&&!pairing();
 if((pages>1u||many)&&opt(13u)==0u){
  for(int i=0;i<2;i++){
   vec2 at=pageArrow(i==1);
   col=mix(col,SNOW,.074*fill(length(p-at)-26.));
   arrowMark((p-at)/.76,col,vec2(0),i==0?-1.:1.,SNOW);
  }
  uint current=many?opt(37u)*15u+c.rows[11]+1u:localPage()+1u;
  uint last=many?opt(38u):pages;
  for(uint d=1u,k=0u;k<4u;k++,d*=10u){
   if(current>=d)tag(p,U_CHR32+16u+current/d%10u,vec2(1740.-float(k)*10.,1014),.62,.5,SNOW);
   if(last>=d)tag(p,U_CHR32+16u+last/d%10u,vec2(1766.+float((last>=1000u?3u:last>=100u?2u:last>=10u?1u:0u)-k)*10.,1014),.62,.5,SNOW);
  }
  tag(p,U_CHR32+15u,vec2(1753,1014),.7,.5,FAINT);
 }
}
uint prefLabel(uint i){
 if(i==THEME_ROW)return U_THEME;
 return i==0u?U_STYLE:i==1u?U_ACCENT:i==2u?U_BG:i==3u?U_MOTION:i==4u?U_SORT:i==5u?U_LAYOUT:i==6u?U_FOCUS:U_SOUND;
}
uint prefValue(uint i){
 if(i==THEME_ROW)return mountains()?U_MOUNTAINS:U_CLASSIC;
 uint v=min(opt(i),2u);
 return i==0u?U_STRIP+v:i==1u?U_LIME+v:i==2u?U_ART+v:i==3u?U_ON+v:i==4u?U_STARS+v:i==5u?U_SPLIT+v:v==2u?U_MUTE:U_RIGHT-v;
}
// The IP or error comes from the native FTP status, after the "FTP " prefix.
void linkAddress(vec2 p,vec2 origin,vec3 ink){
 if(abs(p.y-origin.y)>20.||p.x<origin.x)return;
 float x=origin.x;
 for(uint i=0u;i<21u;i++){
  uint ch=(c.atlas[CORE_FTP_TEXT+2u+i/4u]>>((i&3u)*8u))&255u;
  if(ch<32u||ch>126u)break;
  uint id=U_CHR32+ch-32u;
  float width=tagWidth(id);
  if(p.x<x+width){tag(p,id,vec2(x,origin.y),1.,0.,ink);break;}
  x+=width;
 }
}
void linkPanel(vec2 p,inout vec3 col,bool usb){
 if(p.y<375.||p.y>815.)return;
 uint phase=opt(57u),progress=opt(34u);
 bool mtp=phase>0u&&phase<7u;
 bool busy=progress!=0u&&!mtp;
 uint ftp=mtp?0u:ftpStatus();
 bool textOk=c.atlas[CORE_FTP_TEXT]==0x31505446u;
 uint first=textOk?(c.atlas[CORE_FTP_TEXT+2u]&255u):0u;
 bool address=ftp==1u&&first>=48u&&first<=57u;
 bool failed=usb?phase==7u:ftp==2u;
 bool live=usb?(phase>=3u&&phase<=5u):address;
 bool waiting=usb?mtp&&!live:ftp==1u&&!address;
 bool enabled=usb?!busy&&phase!=6u:!mtp&&!busy&&ftp<=2u;
 vec3 tone=failed?vec3(1,.62,.55):live?vec3(.47,.94,.74):waiting?vec3(1,.81,.47):FAINT;
 uint status=failed?U_FAIL:live?U_FTPACTIVE:waiting?U_WAIT:!usb&&ftp>2u?U_FTPNONE:U_FTPIDLE;
 vec2 button=linkCenter(usb);
 float mid=button.x,left=mid-LINK_HALF.x;
 // Outer rail 294..1626. The 36px inner margin continues below each action.
 float edge=box(p,vec2(mid,595),vec2(328,217),22.);
 col=mix(col,mix(FAINT,tone,live?.6:.1),fill(edge)*(live?.09:.048));
 col=mix(col,tone,line(edge,1.)*(live||failed?.50:.21));
 tag(p,usb?U_USBMARK:U_FTPMARK,vec2(left+19.,438),.98,.5,live?tone:FAINT);
 tag(p,usb?U_MTPTITLE:U_FTPTITLE,vec2(left+56.,420),1.08,0.,SNOW);
 tag(p,usb?U_USBLINE:U_IP,vec2(left+56.,456),.84,0.,FAINT);
 float halfW=tagWidth(status)*.405+31.;
 vec2 badge=vec2(mid+LINK_HALF.x-halfW,436);
 col=mix(col,tone,.11*fill(box(p,badge,vec2(halfW,23),23.)));
 col=mix(col,tone,fill(length(p-badge+vec2(halfW-21.,0))-5.));
 tag(p,status,badge+vec2(10,0),.81,.5,tone);
 col=mix(col,FAINT,.17*fill(box(p,vec2(mid,490),vec2(292,1),1.)));
 if(!usb){
  if(address||(failed&&first!=0u))linkAddress(p,vec2(left,534),failed?tone:SNOW);
  if(!address){
   uint hint=mtp?U_FTPCAUSE:waiting?U_FTPWAIT:failed?U_FTPRETRY:ftp==0u?U_FTPSTART:U_FTPREQ;
   tag(p,hint,vec2(left,failed&&first!=0u?574:534),.92,0.,FAINT);
  }
 }
 if(usb||address){
  float top=usb?534.:574.;
  const float pitch=40.;
  int row=int(floor((p.y-top)/pitch+.5));
  if(row>=0&&row<3){
   float y=top+float(row)*pitch;
   uint index=(usb?3u:0u)+uint(row);
   vec3 ink=row==0?(failed?tone:SNOW):FAINT;
   personalText(p,col,vec2(left,y-5.),index,1.,ink);
  }
 }
 if(progress>=2u&&usb==mtp){
  float width=LINK_HALF.x*clamp(float(progress-2u)/1000.,0.,1.);
  col=mix(col,FAINT,.22*fill(box(p,vec2(mid,678),vec2(LINK_HALF.x,3),3.)));
  if(width>0.)col=mix(col,tone,fill(box(p,vec2(left+width,678),vec2(width,3),min(width,3.))));
 }
 uint action=usb?(mtp?U_MTPOFF:failed?U_MTPRETRY:U_MTPON):(ftp==1u?U_TOGGLEOFF:U_TOGGLEON);
 if(busy&&!usb)action=U_MTPLOCK;
 vec3 ink=enabled?highlight():mix(FAINT,NIGHT,.30);
 float key=box(p,button,LINK_HALF,14.);
 col=mix(col,ink,.105*fill(key)+.44*line(key,1.));
 tag(p,action,button,.94,.5,ink);
}
void libSettings(vec2 p,inout vec3 col){
 if(loadProgressVisible())return;
 bool add=opt(12u)!=0u;
 if(!add&&!rsInlineVisible())return;
 col=mix(col,vec3(.008,.015,.04),.73);
 if(add){
  panelBox(p,col,vec2(960,540),vec2(485,230),33.,false);
  tag(p,U_ADDTITLE,vec2(546,395),1.52,0.,SNOW);
  for(uint i=0u;i<2u;i++){
   vec2 at=vec2(960,513.+100.*float(i));bool lit=opt(12u)==1u+i;
   panelBox(p,col,at,vec2(414,42),16.,lit);
   tag(p,i==0u?U_SD:U_FTP,at-vec2(381,0),1.08,0.,lit?highlight():SNOW);
  }
  tag(p,U_BACK,vec2(546,702),.93,0.,FAINT);return;
 }
 panelBox(p,col,vec2(960,540),vec2(740,404),36.,false);
 uint tab=min(opt(10u),4u);
 tag(p,U_SETTINGS,vec2(295,210),1.48,0.,SNOW);
 tag(p,U_TAB,vec2(1623,208),.9,1.,FAINT);
 for(uint i=0u;i<5u;i++){
  vec2 at=vec2(408.+276.*float(i),300);
  bool activeTab=i==tab;
  float w=tagWidth(U_NETWORK+i)*.93;
  vec3 fg=activeTab?highlight():FAINT;
  tag(p,i==0u?U_FTPMARK:U_PALETTE+i-1u,at-vec2(w*.5+7.,0),.78,.5,fg);
  tag(p,U_NETWORK+i,at+vec2(21,0),.93,.5,fg);
  if(activeTab)col=mix(col,highlight(),fill(box(p,at+vec2(0,40),vec2(w*.5+23,2.7),2.7)));
 }
 col=mix(col,FAINT,.18*fill(box(p,vec2(960,340),vec2(668,1),1.)));
 if(tab==0u){
  linkPanel(p,col,p.x>=960.);
 }else if(tab==4u){
  // System is read-only. Keep version, capacity and history on separate
  // baselines, with the same 294..1626 content rail as Connection.
  tag(p,U_ABOUT,vec2(292,380),1.04,0.,SNOW);
  if(iz2BatteryAvailable()){
   uint state=c.atlas[IZ2_BATTERY+1u],percent=state&255u;
   vec3 tone=(state&256u)!=0u?vec3(.69,.94,.64):percent<=15u?vec3(1,.73,.46):SNOW;
   for(uint k=0u;k<3u;k++){
    uint d=k==0u?100u:k==1u?10u:1u;
    if(percent>=d||d==1u)tag(p,U_CHR32+16u+percent/d%10u,vec2(1467.+18.*float(k),380),.92,.5,tone);
   }
   tag(p,U_CHR32+5u,vec2(1529,380),.92,.5,tone);
   iz2BatteryDraw(p+vec2(225,-300),col);
  }
  for(uint i=0u;i<2u;i++){
   float left=294.+float(i)*676.;
   vec2 mid=vec2(left+328.,463.);
   col=mix(col,FAINT,.076*fill(box(p,mid,vec2(328,50),17.)));
   tag(p,i==0u?U_SDCARD:U_LIBRARY,vec2(left+22.,440),.87,0.,FAINT);
   personalText(p,col,vec2(left+24.,482),3u+i,1.,SNOW);
  }
  tag(p,U_RECENT,vec2(292,552),1.,0.,highlight());
  uint count=iz2ActivityCount();
  if(count==0u){
   tag(p,U_RECENTEMPTY,vec2(960,704),1.,.5,FAINT);
  }else if(p.y>=578.&&p.y<830.){
   // Exactly one row per fragment. The final row ends 20px above the footer.
   uint i=uint((p.y-578.)/42.);
   if(i<count){
    float y=599.+42.*float(i);
    if((i&1u)==0u)col=mix(col,FAINT,.055*fill(box(p,vec2(960,y),vec2(666,21),10.)));
    vec2 q=p-vec2(0,y-14.);
    if(p.x<846.)col=mix(col,SNOW,iz2ActivityText(q,vec2(316,0),i,0u,0u,496u));
    else if(p.x<1490.)col=mix(col,FAINT,iz2ActivityText(q,vec2(852,0),i,0u,32u,496u));
    else col=mix(col,FAINT,iz2ActivityText(q,vec2(1532,0),i,580u,0u,96u));
   }
  }
  // One right-aligned credit line, sharing the Done prompt baseline.
  if(abs(p.y-894.)<21.){
   float handle=1627.-tagWidth(U_GITHUB);
   vec2 mark=vec2(handle-33.,883.);
   tag(p,U_CREDIT,vec2(mark.x-12.,894),1.,1.,FAINT);
   if(p.x>=mark.x&&p.x<mark.x+23.)col=mix(col,SNOW,iz2GithubMark(p-mark));
   tag(p,U_GITHUB,vec2(handle,894),1.,0.,SNOW);
  }
 }else{
  for(uint j=0u;j<settingsCount(tab);j++){
   vec2 at=vec2(960,settingTop(tab)+(float(j)+.5)*settingPitch(tab));bool lit=j==opt(11u);
   panelBox(p,col,at,vec2(666,settingPitch(tab)*.5-8.),15.,lit);
   if(tab==2u&&j>=3u){
    bool light=j==3u;
    uint value=opt(light?33u:55u)!=0u?U_ON:U_OFF;
    tag(p,light?U_LIGHTMODE:U_SIMPLEVIEW,at-vec2(630,0),1.05,0.,SNOW);
    if(light)tag(p,U_REBUILD,at+vec2(252,0),.94,1.,lit?highlight():FAINT);
    tag(p,U_KEYA,at+vec2(438,0),.94,.5,lit?highlight():FAINT);
    tag(p,value,at+vec2(482,0),1.,0.,lit?highlight():FAINT);
    continue;
   }
   uint i=settingsIndex(tab,j);bool restore=tab==2u&&j==1u;
   bool startup=tab==2u&&j==2u;
   tag(p,startup?U_STARTUP:restore?U_RESTORE:prefLabel(i),at-vec2(630,0),1.05,0.,SNOW);
   if(lit&&!restore){
    arrowMark(p,col,at+vec2(354,0),-1.,highlight());
    arrowMark(p,col,at+vec2(630,0),1.,highlight());
   }
   uint startValue=opt(27u)==1u?U_BRAND:opt(27u)==2u?U_STOCKMENU:opt(27u)==0u?U_CHOOSER:U_DASH;
   tag(p,startup?startValue:restore?U_APPLY:prefValue(i),at+vec2(492,0),1.,.5,lit?highlight():FAINT);
  }
  if(tab==3u)tag(p,U_LAYER,vec2(294,744),1.,0.,FAINT);
 }
 if(opt(9u)!=0u)tag(p,opt(9u)==2u?U_ERROR:U_OK,vec2(490,894),.94,0.,opt(9u)==2u?vec3(1,.6,.54):highlight());
 col=mix(col,FAINT,.16*fill(box(p,vec2(960,850),vec2(668,1),1.)));
 tag(p,U_DONE,vec2(293,894),.94,0.,SNOW);
 if(tab>0u&&tab<4u){
  tag(p,U_NAV,vec2(1627.-.94*tagWidth(U_SWAP)-36.,894),.94,1.,FAINT);
  tag(p,U_SWAP,vec2(1627,894),.94,1.,FAINT);
 }
}
