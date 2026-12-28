// Display-only mailbox between the version records and the static label atlas.
const uint LIB=0xf0400u/4u, LIB_SPLIT=0xf0090u/4u;
// The private plane is only present on the full launcher descriptor.
const uint TOOLS_BASE=(8388608u-1024u)/4u;
uint toolsMode(){
 if(uint(c.atlas.length())<TOOLS_BASE+4u+1920u*1080u)return 0u;
 return c.atlas[TOOLS_BASE];
}
uint opt(uint field){return c.atlas[LIB+field];}
vec3 highlight(){return opt(1u)==1u?vec3(.37,.84,1):opt(1u)==2u?vec3(.8,.65,1):vec3(.79,1,.28);}
bool pairing(){return c.atlas[LIB_SPLIT]==2u||c.atlas[LIB_SPLIT]==3u;}
// The hidden Select action must not respond to a touch.
bool canPickSplit(){
 if(c.state.x>=min(15u,c.library.x))return false;
 uint b=524288u+c.state.x*32768u;
 return c.atlas[b+25634u]==0u&&c.atlas[b+25635u]==0u&&
  !(c.atlas[LIB_SPLIT]==3u&&opt(15u)!=0u&&c.atlas[b+25638u]==opt(15u));
}
uint viewMode(){return pairing()||opt(32u)==1u?0u:opt(33u)!=0u?2u:min(2u,opt(0u));}
uint pageSize(){return viewMode()==0u?7u:viewMode()==1u?10u:6u;}
uint localPage(){return min(c.rows[11],14u)/pageSize();}
// Shared by the display and the touch hit test.
float tabX(uint i){return i==0u?615.:i==2u?854.:1093.;}
float tabRadius(uint i){return 113.;}
vec2 pageArrow(bool next){return vec2(next?1825:1681,1014);}
vec2 tileCenter(uint i){
 if(viewMode()==2u)return vec2(430.,230.+118.*float(i));
 if(viewMode()==1u)return vec2(260.+350.*float(i%5u),393.+346.*float(i/5u));
 return vec2(190.+256.*float(i),pairing()?619.:728.);
}
float tileHalf(){return viewMode()==1u?127.:109.;}
vec2 actionCenter(bool edit){
 // List panel centre 1354, button widths 236 and 316, gap 28.
 if(viewMode()==2u)return vec2(1354+(edit?132:-172),825);
 return vec2(edit?482:186,514)+(viewMode()==1u?vec2(1160,-320):vec2(0));
}
// Preserve the eight-field record and remember the previous Classic backdrop.
const uint THEME_ROW=32u; // UI-only identifier, never used as a mailbox index.
bool mountains(){return opt(2u)>=3u&&opt(2u)<6u;}
uint settingsCount(uint tab){return tab==1u?(mountains()?4u:5u):tab==2u?(opt(63u)!=0u?3u:5u):tab==3u?3u:0u;}
uint settingsIndex(uint tab,uint row){
 if(tab!=1u)return (tab==2u?4u:5u)+row;
 return row==0u?0u:row==1u?THEME_ROW:row==2u?1u:row==3u&&!mountains()?2u:3u;
}
// Size the modal around the actual number of rows, including confirmation
// screens. Compute and fragment stages share the very same touch geometry.
float actionInset(){return 38.*float(6u-clamp(opt(31u),1u,6u));}
vec2 actionRow(uint index){return vec2(960,442.+actionInset()+76.*float(index));}
float actionBottom(){return 914.-actionInset();}
// Same inset for the card edge, action, and its touch target.
const vec2 LINK_HALF=vec2(292,36);
vec2 linkCenter(bool usb){return vec2(usb?1298.:622.,740.);}
float settingPitch(uint tab){return tab==1u||tab==2u?88.:102.;}
float settingTop(uint tab){return 370.;}
bool isFavorite(uint b){return c.atlas[b+25633u]==0x46415631u;}
#ifndef HB_READONLY
void setOpt(uint field,uint value){c.atlas[LIB+field]=value;}
bool libraryDown(){return hbTouchCount()>0u&&(c.touch[6]&2u)==0u;}
bool insideKey(vec2 p,vec2 origin,vec2 span){return all(lessThanEqual(abs(p-origin),span));}
uint dialogStick(){
 vec2 stick=hbStick(false);
 c.motion.w=max(0.,c.motion.w-FOCUS_DT);
 if(abs(stick.y)<.6||abs(stick.y)<abs(stick.x)||c.motion.w>0.)return 0u;
 c.motion.w=.19;return stick.y>0.?HB_UP:HB_DOWN;
}
void settingsInput(uint pressed){
 pressed|=dialogStick();
 bool touch=libraryDown(),tap=touch&&c.library.w==0u;
 vec2 p=touch?hbTouch(0u)*1.5:vec2(0);
 c.library.w=uint(touch);if(touch)c.bag[7]=1u; // Modal taps must never reach the library on release.
 if((pressed&HB_B)!=0u||(tap&&p.y>852.&&p.x<505.)||(tap&&!insideKey(p,vec2(960,540),vec2(740,404)))){rsPut(8u,0u);return;}
 uint tab=min(opt(10u),4u),row=opt(11u);
 if((pressed&HB_L)!=0u)tab=(tab+4u)%5u;
 if((pressed&HB_R)!=0u)tab=(tab+1u)%5u;
 if(tap&&p.y>259.&&p.y<341.&&p.x>=270.&&p.x<1650.)tab=uint((p.x-270.)/276.);
 if(tab!=opt(10u)){row=0u;setOpt(9u,0u);}
 if(tab==0u&&opt(34u)==0u){
  if((pressed&HB_Y)!=0u||(tap&&insideKey(p,linkCenter(true),LINK_HALF)))setOpt(47u,2u);
  else if((pressed&HB_A)!=0u||(tap&&insideKey(p,linkCenter(false),LINK_HALF)))setOpt(47u,1u);
 }
 uint n=settingsCount(tab);
 if(n>0u){
  row=min(row,n-1u);
  if((pressed&HB_UP)!=0u)row=(row+n-1u)%n;
  if((pressed&HB_DOWN)!=0u)row=(row+1u)%n;
  if(tap&&p.x>=294.&&p.x<1626.&&p.y>=settingTop(tab)&&p.y<settingTop(tab)+float(n)*settingPitch(tab)){
   row=uint((p.y-settingTop(tab))/settingPitch(tab));
   if(tab==2u&&row==3u)pressed|=p.x>=944.&&p.x<=1240.?HB_Y:HB_A;
   else pressed|=(p.x>=1265.&&p.x<1385.&&!(tab==2u&&row==1u))?HB_LEFT:HB_A;
  }
  if(tab==2u&&row==4u){
   if((pressed&(HB_LEFT|HB_RIGHT|HB_A))!=0u)setOpt(8u,7u);
  }else if(tab==2u&&row==3u){
   if((pressed&HB_Y)!=0u)setOpt(8u,6u);
   else if((pressed&HB_A)!=0u)setOpt(8u,5u);
  }else if(tab==2u&&row==2u){
   bool back=(pressed&HB_LEFT)!=0u, forward=(pressed&(HB_RIGHT|HB_A))!=0u;
   if(back!=forward){setOpt(8u,back?4u:3u);setOpt(9u,0u);}
  }else if(tab==2u&&row==1u){
   if((pressed&HB_A)!=0u)setOpt(8u,2u);
  }else if((pressed&(HB_LEFT|HB_RIGHT|HB_A))!=0u){
   uint i=settingsIndex(tab,row),k=i==3u||i==5u||i==6u?2u:3u;
   if(i==THEME_ROW)setOpt(2u,(opt(2u)+3u)%6u);
   else setOpt(i,(opt(i)+((pressed&HB_LEFT)!=0u?k-1u:1u))%k);
   setOpt(8u,1u);setOpt(9u,0u);
  }
 }
 setOpt(10u,tab);setOpt(11u,row);
}
void addInput(uint pressed){
 bool down=libraryDown(),tap=down&&c.library.w==0u;
 vec2 p=down?hbTouch(0u)*1.5:vec2(0);c.library.w=uint(down);if(down)c.bag[7]=1u;
 uint choice=opt(12u);
 if((pressed&(HB_B|HB_X))!=0u||(tap&&p.x<735.&&p.y>671.)||(tap&&!insideKey(p,vec2(960,540),vec2(485,230)))){setOpt(12u,0u);return;}
 if((pressed&(HB_UP|HB_DOWN))!=0u)choice=3u-choice;
 if(tap&&insideKey(p,vec2(960,563),vec2(414,100))){choice=p.y<563.?1u:2u;pressed|=HB_A;}
 setOpt(12u,choice);
 if((pressed&HB_A)!=0u){
  setOpt(12u,0u);
  if(choice==1u){c.piece.x=1;c.piece.y=0;c.library.w=0u;}
  else{rsPut(8u,1u);setOpt(10u,0u);setOpt(11u,0u);}
 }
}
#endif
