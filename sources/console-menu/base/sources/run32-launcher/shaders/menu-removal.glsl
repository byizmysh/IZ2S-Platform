#include "focus-type.glsl"
// Menu-owned ABI-1 scratch: dialog=940, request=944, sequence=948.
// The host queues the same operation used by the PC panel, at a menu boundary.
bool menuRemovalInput(uint pressed){
 if(c.rows[18]!=0u){if((pressed&(HB_A|HB_B|HB_MINUS))!=0u||libraryDown()){
  if(libraryDown()){c.bag[7]=1u;c.library.w=1u;}c.rows[18]=0u;
 }hbEndFrame();return true;}
 if(c.rows[16]!=0u){hbEndFrame();return true;}
 bool touching=hbTouchCount()>0u&&(c.touch[6]&2u)==0u;
 vec2 point=touching?hbTouch(0u)*1.5:vec2(0);
 bool tap=touching&&c.library.w==0u;
 if((c.rows[15]&0x80000000u)!=0u){
  uint slot=c.rows[15]&255u,n=min(opt(31u),6u);
  uint choice=min((c.rows[15]>>8u)&15u,max(n,1u)-1u);
  bool back=(pressed&(HB_B|HB_Y|HB_MINUS))!=0u||(tap&&insideKey(point,vec2(1310,actionBottom()),vec2(85,34)));
  if(opt(35u)!=0u){
   // Borrow the search keyboard, restoring its query and cursor on both exits.
   if(c.rows[1]==0u){
    for(uint i=0u;i<6u;i++)setOpt(48u+i,c.rows[2u+i]);
    c.rows[1]=1u;c.rows[2]=min(opt(36u),16u);c.rows[7]=0u;
    for(uint i=0u;i<4u;i++)c.rows[3u+i]=opt(58u+i);
    if(touching)c.bag[7]=1u;
   }else{
    bool cancel=(pressed&(HB_B|HB_MINUS|HB_X))!=0u||(tap&&insideKey(point,vec2(1290,799),vec2(82,30)));
    focusSearchInput(pressed);
    if(c.rows[1]==0u){
     if(!cancel){
      setOpt(36u,c.rows[2]);
      for(uint i=0u;i<4u;i++)setOpt(58u+i,c.rows[3u+i]);
      c.rows[16]=0x80000500u|slot;
     }
     setOpt(35u,0u);
     for(uint i=0u;i<6u;i++)c.rows[2u+i]=opt(48u+i);
    }
   }
   hbEndFrame();return true;
  }
  if(slot==0u||slot>min(c.library.x,15u))c.rows[15]=0u;
  else if(back){
   if(opt(30u)==0u||opt(30u)==7u)c.rows[15]=0u;
   else c.rows[16]=0x80000200u|slot;
  }else if(n>0u){
   pressed|=dialogStick();
   if((pressed&HB_UP)!=0u)choice=(choice+n-1u)%n;
   if((pressed&HB_DOWN)!=0u)choice=(choice+1u)%n;
   bool action=(pressed&HB_A)!=0u;
   if(tap)for(uint i=0u;i<n;i++)if(insideKey(point,actionRow(i),vec2(415,32))){choice=i;action=true;}
   uint code=opt(40u+choice),op=0u;
   if(action&&tap&&point.x>=1130.&&opt(30u)==1u&&choice<3u)op=3u;
   else if(action){
    if(code==7u){c.rows[15]=slot;setOpt(31u,0u);}
    else op=1u;
   }else if((pressed&HB_X)!=0u&&opt(30u)==1u&&choice<3u)op=3u;
   else if(opt(30u)==4u||code==15u){
    if((pressed&HB_LEFT)!=0u)op=6u;
    if((pressed&HB_RIGHT)!=0u)op=7u;
   }
   if((c.rows[15]&0x80000000u)!=0u)c.rows[15]=(c.rows[15]&0xfffff0ffu)|(choice<<8u);
   if(op!=0u)c.rows[16]=0x80000000u|slot|(op<<8u);
  }
  if(touching)c.bag[7]=1u;c.library.w=touching?1u:0u;hbEndFrame();return true;
 }
 if(c.rows[15]!=0u){
  bool cancel=(pressed&(HB_B|HB_MINUS))!=0u||(tap&&all(lessThanEqual(abs(point-vec2(1130,646)),vec2(140,32))));
  bool confirm=(pressed&HB_A)!=0u||(tap&&all(lessThanEqual(abs(point-vec2(790,646)),vec2(140,32))));
  if(cancel)c.rows[15]=0u;
  else if(confirm){c.rows[16]=c.rows[15];c.rows[17]=c.rows[17]>=0xfffffffeu?1u:c.rows[17]+1u;c.rows[15]=0u;}
  if(touching)c.bag[7]=1u;c.library.w=touching?1u:0u;hbEndFrame();return true;
 }
 bool real=c.transition.y==0.0&&focusOrdinal(c.state.x,false)<focusCount(false)&&c.piece.x==0&&c.rows[1]==0u&&c.bagMeta.y==0u&&c.state.x<min(c.library.x,15u);
 if(real&&!pairing()&&((pressed&HB_Y)!=0u||(tap&&all(lessThanEqual(abs(point-actionCenter(true)),vec2(157,43)))))){
  setOpt(31u,0u);setOpt(30u,0u);setOpt(35u,0u);c.rows[15]=0x80000000u|(c.state.x+1u);if(touching)c.bag[7]=1u;c.library.w=touching?1u:0u;hbEndFrame();return true;
 }
 return false;
}
