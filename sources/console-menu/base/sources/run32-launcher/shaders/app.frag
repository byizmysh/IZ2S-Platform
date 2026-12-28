#version 450
#extension GL_GOOGLE_include_directive : require
layout(location=0) out vec4 outColor;
#define STATE_ACCESS readonly
#include "launcher-state.glsl"
#define HB_READONLY
#include "hb.glsl"
#include "packed-coverage.glsl"
#include "resilience.glsl"
#include "launcher-text.glsl"
#include "iz-draw.glsl"
#include "focus-layout.glsl"
#include "library.glsl"
#include "focus-library.glsl"
#include "iz2-layout.glsl"
#include "focus-ui.glsl"
#include "load-progress.glsl"
#include "load-progress-draw.glsl"
#include "nro-preview.glsl"
#include "app-settings-draw.glsl"
#include "run10-chrome.glsl"
#include "focus-icons.glsl"
#include "library-labels.glsl"
#include "focus-light.glsl"
#include "features.glsl"
#include "app-menu.glsl"
#if defined(IZ_CALC) || defined(IZ_STREAM) || defined(IZ_CONTROLLERS)
#include "tiny-calc.glsl"
#include "mini-text.glsl"
#endif
#ifdef IZ_CALC
#include "tiny-calc-draw.glsl"
#endif
#ifdef IZ_STREAM
#include "pc-screen.glsl"
#define IZ_STREAM_FOCUS_TEXT 1
#include "pc-screen-draw.glsl"
#ifdef IZ_VACOOTUBE_MENU
#include "vacootube-menu.glsl"
#endif
#ifdef IZ_GTAV_HUD
#include "gtav-hud.glsl"
#endif
#endif
#ifdef IZ_CONTROLLERS
#include "controller-hub.glsl"
#include "controller-hub-draw.glsl"
#endif
vec3 notification(vec2 p,vec3 col){
 if(rsInlineVisible()||opt(12u)!=0u)return col;
 float left=uintBitsToFloat(c.atlas[TOAST+4u]);if(c.atlas[TOAST]!=0x495a4e31u||left<=0.0)return col;
 float age=TOAST_SECONDS-left,fade=smoothstep(0.0,.18,age)*smoothstep(0.0,.25,left);vec2 center=vec2(1604,915)+vec2(0,(1.0-fade)*12.0);float d=box(p,center,vec2(252,65),13.0);
 col=mix(col,vec3(.015),fill(box(p,center+vec2(0,7),vec2(254,67),15))*.55*fade);
 col=mix(col,vec3(.08,.10,.22),fill(d)*.96*fade);col=mix(col,vec3(.34,.43,.62),line(d,.65)*fade);
 float stripe=box(p,center-vec2(250,0),vec2(1.6,44),1.5);col=mix(col,BLUE,fill(stripe)*fade);
 vec4 pic=appIcon(p,center-vec2(203,1),TOAST_SLOT,48.0,BLUE);col=mix(col,pic.rgb,pic.a*fade);
 col=mix(col,MUTED,focusText(p,center+vec2(-159,-35),F_SUCCESS,1.0)*fade);
 float width=float(c.atlas[TOAST_SLOT+25600u]),scale=min(.9,315.0/max(width,1.0));col=mix(col,INK,focusLabel(p,center+vec2(-159,-3),TOAST_SLOT,scale)*fade);
 vec2 tick=center+vec2(213,-28);float mark=min(stroke(p,tick+vec2(-6,0),tick+vec2(-1,5)),stroke(p,tick+vec2(-1,5),tick+vec2(9,-6)));col=mix(col,BLUE,fill(mark-1.2)*fade);
 float track=box(p,center+vec2(24,45),vec2(183,1.2),1.0);col=mix(col,vec3(.24,.28,.21),fill(track)*fade);float w=183.0*clamp(left/TOAST_SECONDS,0,1);col=mix(col,BLUE,fill(box(p,center+vec2(-159+w,45),vec2(w,1.2),1.0))*fade);
 return col;
}
#include "resilience-draw.glsl"
#include "iz2-menu.glsl"
#include "library-draw.glsl"
#include "menu-removal-draw.glsl"
#include "menu-install.glsl"
vec3 focusSearchDraw(vec2 p,vec3 col){
 col*=.24;
 panelBox(p,col,vec2(960,540),vec2(458,314),32.,false);
 tag(p,opt(35u)!=0u?U_RENAME:U_FIND,vec2(564,289),1.24,0.,SNOW);
 col=mix(col,NIGHT,fill(box(p,vec2(960,387),vec2(396,38),14.)));
 tag(p,U_LENS,vec2(606,386),.92,.5,FAINT);
 if(c.rows[2]==0u&&opt(35u)==0u)tag(p,U_TYPE,vec2(647,386),1.,0.,FAINT);
 else if(p.x>=646.&&p.x<1030.){
  uint i=uint((p.x-646.)/24.);
  if(i<min(16u,c.rows[2])){
   uint ch=focusQuery(i);if(opt(35u)==0u&&ch>=97u&&ch<=122u)ch-=32u;
   if(ch>=32u&&ch<=126u)tag(p,U_CHR32+ch-32u,vec2(658.+24.*float(i),386),1.,.5,SNOW);
  }
 }
 if(p.x>=560.&&p.x<1360.&&p.y>=444.&&p.y<754.){
  uint i=uint((p.x-560.)/100.)+8u*uint((p.y-444.)/62.);
  vec2 at=focusKeyCenter(i);
  bool current=i==c.rows[7];
  col=mix(col,current?highlight():vec3(.143,.188,.29),fill(box(p,at,vec2(45,26),11.)));
  uint code=focusKeyCode(i);
  uint id=i<36u?U_CHR32+code-(code>=97u?64u:32u):U_SPACEBAR+i-36u;
  tag(p,id,at,i<36u?1.:.79,.5,current?NIGHT:SNOW);
 }
 tag(p,U_SELECT,vec2(564,799),.91,0.,SNOW);
 tag(p,U_BACK,vec2(1357,799),.91,1.,SNOW);
 flushTag(col);return col;
}
void drawLibraryContent(vec2 p,inout vec3 col){
 uint tool=toolsMode();
 if(tool==0u){if(p.y>=100.&&p.y<950.){libDraw(p,col);flushTag(col);}return;}
 uint offset=uint(p.y)*1920u+uint(p.x);
 uint sampleWord=c.atlas[TOOLS_BASE+4u+offset];
 vec3 layer=unpackUnorm4x8(sampleWord).rgb;
 if(tool==3u){col=mix(col,layer,1.);return;}
 if(tool==2u)col*=1.-.58*smoothstep(125.,235.,p.y);
 if(p.y>=143. && (tool!=1u||p.y<950.) && (sampleWord>>24u)!=0u){
   if((sampleWord&0xffffffu)==0x58ffcau)layer=highlight();
   col=mix(col,layer,1.);
 }

}
void drawLibraryFooter(vec2 p,inout vec3 col){
 uint tool=toolsMode();
 if(tool==0u)loadProgressDraw(p,col,vec2(80,835),vec2(730,128));
 if(tool<2u){libFooter(p,col);flushTag(col);}
}
void main(){
 vec2 p=gl_FragCoord.xy;
#ifdef IZ_CONTROLLERS
 if(c.atlas[CB+7u]==CMAGIC&&c.atlas[CB+1u]==3u){outColor=vec4(controllerHubDraw(p),1);return;}
#endif
#ifdef IZ_CALC
 if(c.atlas[CB+7u]==CMAGIC&&c.atlas[CB+1u]==1u){outColor=vec4(notification(p,calcDraw(p)),1);return;}
#endif
#ifdef IZ_STREAM
 if(c.atlas[CB+7u]==CMAGIC&&c.atlas[CB+1u]==2u){vec3 video;
#ifdef IZ_GTAV_HUD
 if(c.atlas[SB+40u]==5u)video=gtavStreamDraw(p);else
#endif

#ifdef IZ_VACOOTUBE_MENU
 if(vacooMenuActive())video=vacooMenuDraw(p);else
#endif
 video=streamDraw(p);
 outColor=vec4(c.atlas[SB+41u]==1u?notification(p,video):video,1);return;}
#endif
 vec3 col=focusBackground(p);
 drawLibraryContent(p,col);
 if(toolsMode()!=3u){libHead(p,col);flushTag(col);}
 drawLibraryFooter(p,col);
 libSettings(p,col);flushTag(col);
 if(c.rows[1]!=0u)col=focusSearchDraw(p,col);
 col=menuRemovalDraw(p,col,1008.0);col=menuInstallDraw(p,col);col=nroPreviewDraw(p,col);col=menuLaunchErrorDraw(p,col);
 col=notification(p,col);

 outColor=vec4(iz2LaunchTransition(p,col),1);
}
