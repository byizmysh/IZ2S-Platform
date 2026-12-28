// Absolute slots stay stable across layouts. Only ordinals change with filters.
bool footerHit(vec2 p,vec2 span){
 return abs(p.y-FOOT_Y)<=49.&&p.x>=span.x-14.&&p.x<=span.y+14.;
}
void libraryStep(uint pressed,uint filters){
 if(opt(13u)!=0u){
  bool touch=libraryDown();
  if(touch&&c.library.w==0u){
   vec2 point=hbTouch(0u)*1.5;
   if(insideKey(point,vec2(960,656),vec2(474,90)))setOpt(16u,point.x<960.?1u:2u);
   if(footerHit(point,FOOT_BACK))setOpt(16u,3u);
   if(footerHit(point,FOOT_START))setOpt(16u,4u);
  }
  c.library.w=uint(touch);hbEndFrame();return;
 }
 bool search=c.rows[1]!=0u,picker=c.piece.x!=0;
 if(search){focusSearchInput(pressed);pressed=0u;filters=0u;}
 bool down=!search&&libraryDown(),split=pairing();
 vec2 p=down?hbTouch(0u)*1.5:c.flow.zw;
 if(down&&c.library.w==0u){c.flow.zw=p;c.bag[7]=0u;}
 bool tap=!search&&!down&&c.library.w!=0u&&c.bag[7]==0u;
 if(!search)c.library.w=uint(down);
 bool open=(pressed&HB_A)!=0u;
 bool reset=false;
 if(split&&tap){
  if(footerHit(p,FOOT_BACK))setOpt(16u,3u);
  if(footerHit(p,FOOT_SELECT)&&focusCount(false)>0u&&canPickSplit())open=true;
  if(c.atlas[LIB_SPLIT]==3u&&insideKey(p,vec2(510,357),vec2(431,85)))setOpt(16u,6u);
 }
 if(picker&&((pressed&(HB_B|HB_X))!=0u||(tap&&footerHit(p,FOOT_BACK)))){c.piece.x=0;c.library.w=0u;hbEndFrame();return;}
 if(picker&&(pressed&HB_MINUS)!=0u){c.rows[1]=1u;hbEndFrame();return;}
 if(!split&&!picker&&!search){
  bool toolsEdge=opt(32u)==0u&&((filters==HB_L&&c.rows[0]==0u)||(filters==HB_R&&c.rows[0]==3u));
  if(toolsEdge||(pressed&HB_PLUS)!=0u||(tap&&insideKey(p,vec2(1332,80),vec2(113,42)))){
   setOpt(47u,5u);
   hbEndFrame();return;
  }
  bool recent=opt(32u)==1u,groups=c.rows[0]==3u&&opt(62u)==0u;
  bool clockTap=tap&&distance(p,vec2(420,80))<41.;
  if((pressed&256u)!=0u||clockTap||(recent&&(((pressed&HB_B)!=0u&&c.rows[2]==0u)||(tap&&footerHit(p,vec2(510,641)))))){
   setOpt(28u,1u);hbEndFrame();return;
  }
  if(opt(32u)>=2u&&tap&&footerHit(p,vec2(510,641))){setOpt(28u,3u);hbEndFrame();return;}
  bool games=c.rows[0]==2u&&opt(32u)==0u;
  if(games&&((pressed&HB_X)!=0u||(tap&&footerHit(p,vec2(68,640))))){
   setOpt(46u,1u);hbEndFrame();return;
  }
  if(!recent&&groups&&((pressed&HB_X)!=0u||(tap&&footerHit(p,vec2(68,480))))){
   setOpt(28u,2u);hbEndFrame();return;
  }
  if(opt(32u)>=2u&&(pressed&HB_B)!=0u&&c.rows[2]==0u){
   setOpt(28u,3u);hbEndFrame();return;
  }
  if(filters==HB_L||filters==HB_R){
   bool right=filters==HB_R;
   c.rows[0]=c.rows[0]==2u?(right?3u:0u):c.rows[0]==3u?(right?0u:2u):(right?2u:3u);reset=true;
  }
  if(tap&&p.y<140.){
   for(uint i=0u;i<4u;i++)if(i!=1u&&insideKey(p,vec2(tabX(i),80),vec2(tabRadius(i)+2.,42.))){
    c.rows[0]=i;reset=true;break;
   }
   if(p.x>=1468.&&p.x<1573.)pressed|=HB_MINUS;
   if(p.x>=1573.&&p.x<1650.){setOpt(10u,0u);setOpt(11u,0u);rsPut(8u,1u);}
  }
  if(reset&&opt(32u)!=0u){setOpt(28u,3u);hbEndFrame();return;}
  if(tap&&p.y>950.){
   if(recent||groups||games){
    if(!recent&&footerHit(p,vec2(708,941)))rsPut(8u,1u);
    if(footerHit(p,vec2(988,1214)))pressed|=c.rows[2]>0u?HB_B:HB_MINUS;
   }else{
    vec2 searchArea=c.rows[2]>0u?FOOT_CLEAR:FOOT_SEARCH;
    if(opt(55u)==0u&&footerHit(p,FOOT_ADD))pressed|=HB_X;
    else if(footerHit(p,FOOT_OPTIONS))rsPut(8u,1u);
    else if(footerHit(p,searchArea))pressed|=c.rows[2]>0u?HB_B:HB_MINUS;
   }
   if(!recent&&footerHit(p,vec2(1268,1445))){setOpt(28u,1u);hbEndFrame();return;}
  }
  if((pressed&HB_B)!=0u){c.rows[2]=0u;reset=true;}
  if((pressed&HB_MINUS)!=0u)c.rows[1]=1u;
  if(!recent&&!groups&&!games&&opt(55u)==0u&&(pressed&HB_X)!=0u)setOpt(12u,1u);
  if(c.rows[1]!=0u||opt(12u)!=0u||rsVisible()){hbEndFrame();return;}
 }
 focusRebuild(picker);
 if(search){hbEndFrame();return;}
 uint n=focusCount(picker),count=max(1u,n),size=pageSize(),old=c.rows[11];
 uint selected=(reset||old>=n)?0u:old;
 int dx=int((pressed&HB_RIGHT)!=0u)-int((pressed&HB_LEFT)!=0u);
 int dy=int((pressed&HB_DOWN)!=0u)-int((pressed&HB_UP)!=0u);
 vec2 stick=hbStick(false);
 c.motion.w=max(0.,c.motion.w-FOCUS_DT);
 if(length(stick)>.56&&c.motion.w==0.){
  if(abs(stick.x)>abs(stick.y))dx=stick.x>0.?1:-1;else dy=stick.y>0.?-1:1;
  c.motion.w=.18;
 }
 if(down&&abs(p.x-c.flow.z)>95.&&p.y>190.){
  dx=p.x<c.flow.z?1:-1;c.flow.zw=p;c.bag[7]=1u;
 }
 int step=dx+(!picker&&viewMode()==1u?5:1)*dy;
 if(!picker&&!split&&opt(20u)>1u&&step!=0&&(int(selected)+step<0||int(selected)+step>=int(n))){
  setOpt(39u,step<0?2u:1u);hbEndFrame();return;
 }
 if(step!=0)selected=uint((int(selected)+step+int(count)*6)%int(count));
 if(picker){
  if(tap)for(uint i=0u;i<n;i++)if(focusCardHit(p,float(i))){open=selected==i;selected=i;break;}
  c.piece.y=int(n==0u?0u:focusIndex(selected));c.rows[11]=selected;
  c.flow.x=clamp(float(selected)-2.,0.,max(float(n)-7.,0.));
  if(open&&n>0u)menuInstallOpen(uint(c.piece.y));
  hbEndFrame();return;
 }
 if(tap){
  if(!split&&insideKey(p,actionCenter(false),vec2(119,43)))open=true;
  bool previous=distance(p,pageArrow(false))<=40.;
  if((count>size||opt(20u)>1u)&&(previous||distance(p,pageArrow(true))<=40.)){
   uint pages=(count+size-1u)/size;
   if(!split&&opt(20u)>1u&&(previous?selected<size:selected/size+1u>=pages)){setOpt(39u,previous?2u:1u);hbEndFrame();return;}
   selected=((selected/size+(previous?pages-1u:1u))%pages)*size;
  }
  uint start=selected/size*size;
  for(uint i=0u;i<size&&start+i<n;i++){
   vec2 span=viewMode()==2u?vec2(350,55):vec2(tileHalf()+7.,tileHalf()+22.);
   if(insideKey(p,tileCenter(i),span)){open=selected==start+i;selected=start+i;break;}
  }
 }
 c.state.x=n>0u?focusIndex(selected):min(c.library.x,15u);
 c.rows[11]=selected;c.stats.y=0u;c.rows[12]=0u;c.rows[13]=0u;
 if(open&&n>0u&&c.atlas[524288u+c.state.x*32768u+25634u]!=4u){
  if(split){if(canPickSplit())c.reserved.y=c.state.x+1u;}
  else launchSelection();
 }
 iz2Animate(false,c.state.x,n==0u,pressed);
 c.motion.y=float(c.state.x);c.motion.z=0;hbEndFrame();
}
