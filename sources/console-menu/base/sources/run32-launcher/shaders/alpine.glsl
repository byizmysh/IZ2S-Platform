// Fixed 1920 x 1080 scene. Each screen column uses five precomputed words.
// The two distant ridges, snow line and tree line follow the launch preview.
vec2 peakPair(uint word){
 return vec2(word&65535u,word>>16u)*.0625;
}
float rising(float y,float edge){return clamp(y-edge+.5,0.,1.);}
#ifdef IZ_FIRST_SKY
const uint U_RIDGES=65536u/4u;
#define RIDGE(i) s.words[256u+(i)]
#else
#define RIDGE(i) c.atlas[(i)]
#endif
#ifndef IZ_FIRST_SKY
// Four unevenly spaced reflections over two lunar orbits. Sample the same
// baked profile as the ridge, including its vertical parallax.
vec3 summitGlint(vec2 p,float seconds,float drift,float lift){
 if(p.y<210.||p.y>378.||p.x<950.)return vec3(0.);
 float time=fract(seconds*(.20/6.28318530718))*31.415926536;
 // Horizontal position, peak time, scale and tilt.
 vec4 peak=time<6.?vec4(1655.,2.2,1.,.15):
           time<13.?vec4(993.,9.3,.76,-.22):
           time<22.?vec4(1801.,17.5,.9,.28):vec4(1231.,25.9,.8,-.12);
 float age=time-peak.y;
 if(age<=-.43||age>=.88||abs(p.x-peak.x)>36.)return vec3(0.);
 vec2 height=peakPair(RIDGE(U_RIDGES+uint(peak.x)*5u));
 float top=peak.x<1000.?height.x-3.*lift:height.y-2.5*drift;
 vec2 d=p-vec2(peak.x+.5,top);
 float pulse=smoothstep(-.43,0.,age)*(1.-smoothstep(0.,.88,age));
 d/=peak.z*(.55+.45*pulse);
 float rr=dot(d,d);
 if(rr>=1296.)return vec3(0.);
 vec2 q=abs(d+peak.w*vec2(d.y,-d.x));
 vec2 rays=max(vec2(0.),1.-q/vec2(17.,23.));
 float flare=dot(rays*rays,exp2(-q.yx*q.yx*.9));
 float halo=exp2(-rr*.0065)*(1.-smoothstep(625.,1296.,rr));
 return pulse*(vec3(.30,.39,.62)*halo+
               vec3(1.,.98,.88)*(1.3*exp2(-rr*.17)+.91*flare));
}
#endif
vec3 alpineSky(vec2 p,float seconds,bool muted){
 // Match the native clock wrap. All offsets are zero on the first frame.
 float angle=.40*seconds, drift=sin(angle), lift=1.-cos(angle);
 vec2 uv=p/vec2(1920.,1080.);
 vec2 q=(p-vec2(1430.,281.))/vec2(689.,546.);
 float r=length(q-vec2(0.,.50));
 vec3 sky=mix(vec3(1.,.706,.604),vec3(.769,.498,.831),smoothstep(.0,.31,r));
 sky=mix(sky,vec3(.353,.322,.682),smoothstep(.31,.56,r));
 sky=mix(sky,vec3(.094,.173,.396),smoothstep(.56,.85,r));
 sky=mix(sky,vec3(.051,.09,.231),smoothstep(.85,1.05,r));
 // A stable star field, with different intensity and position in each cell.
 vec2 tile=p/vec2(56.,47.);
 vec3 h=fract(floor(tile).xyx*vec3(.1031,.1030,.0973));
 h=h+dot(h,h.yzx+33.33);
 vec3 noise=fract((h.xxy+h.yzz)*h.zyx);
 float star=length((fract(tile)-.1-.8*noise.xy)*vec2(56.,47.));
 sky=mix(sky,vec3(.99,.97,1.),(.24+.63*noise.z)*(.87+.13*cos(angle*3.+noise.y*6.28))*(1.-smoothstep(.05,.75+noise.z,star)));
 vec2 moon=p-vec2(1430.+40.*drift,281.-20.*lift);
 float dist=length(moon)-119.;
 float glow=exp2(-max(dist,0.)*.017);
 sky=mix(sky,vec3(1.,.85,.78),(.54+.055*lift)*glow);
 vec3 face=mix(vec3(1.,.988,.89),vec3(1.,.894,.855),clamp(.5+(moon.x+moon.y)/336.,0.,1.));
 sky=mix(sky,face,1.-smoothstep(-.75,.75,dist));
 uint index=U_RIDGES+uint(clamp(p.x,0.,1919.))*5u;
 vec2 farY=peakPair(RIDGE(index));
 vec2 forest=peakPair(RIDGE(index+2u));
 // Pan the two foreground ridges and trees as a unit. Interpolate the
 // heights between columns to keep subpixel motion smooth at idle.
 float x=clamp(p.x-.5-13.*drift*smoothstep(0.,120.,p.x)*(1.-smoothstep(1800.,1919.,p.x)),0.,1919.);
 uint a=U_RIDGES+uint(x)*5u,b=min(a+5u,U_RIDGES+1919u*5u);
 vec2 nearY=mix(peakPair(RIDGE(a+1u)),peakPair(RIDGE(b+1u)),fract(x));
 forest.x=mix(peakPair(RIDGE(a+2u)).x,peakPair(RIDGE(b+2u)).x,fract(x));
 nearY+=vec2(2.,4.)*lift;
 forest.x+=5.*lift;
 float y=p.y;
 farY.x-=3.*lift;
 vec3 horizon=mix(vec3(.384,.337,.667),vec3(.93,.588,.675),smoothstep(247.,538.,y));
 sky=mix(sky,horizon,rising(y,farY.x));
 vec3 ridge=mix(vec3(.192,.325,.678),vec3(.384,.333,.678),smoothstep(290.,490.,y+.19*(p.x-1500.)));
 ridge=mix(ridge,vec3(.125,.18,.396),smoothstep(470.,690.,y));
 float ridgeY=y+2.5*drift;
 if(forest.y>0.){
  vec2 e=peakPair(RIDGE(index+3u)),f=peakPair(RIDGE(index+4u));
  float snow=1.-rising(ridgeY,forest.y)+rising(ridgeY,e.x)-rising(ridgeY,e.y)+rising(ridgeY,f.x)-rising(ridgeY,f.y);
  ridge=mix(ridge,mix(vec3(1.,.945,.957),vec3(.624,.545,.776),smoothstep(270.,450.,y)),snow);
 }
 sky=mix(sky,ridge,rising(ridgeY,farY.y));
 sky=mix(sky,mix(vec3(.259,.286,.576),vec3(.137,.169,.376),uv.y),rising(y,nearY.x));
 sky=mix(sky,mix(vec3(.173,.259,.561),vec3(.063,.125,.298),uv.y),rising(y,nearY.y));
 sky=mix(sky,vec3(.043,.086,.184),rising(y,forest.x));
 // Leave the left side quiet for the app title. Dim busy multi-column layouts.
 float light=smoothstep(.31,.74,uv.x)*mix(.19,1.,smoothstep(.0,.188,uv.y))*(1.-smoothstep(.46,.79,uv.y));
 if(muted)light*=.38;
 vec3 base=mix(vec3(.051,.098,.196),vec3(.043,.075,.157),smoothstep(.42,.79,uv.y));
#ifndef IZ_FIRST_SKY
 if(seconds>0.)sky+=summitGlint(p,seconds,drift,lift);
#endif
 return mix(base,sky,light);
}
#undef RIDGE
