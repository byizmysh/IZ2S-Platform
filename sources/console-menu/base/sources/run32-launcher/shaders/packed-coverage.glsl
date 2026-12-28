// Four bounded taps from a packed grayscale atlas. Clamp the addresses before
// loading, then mask taps outside the rectangle to preserve its zero border.
// One vector calculation replaces four copies of the scalar bounds/read CFG.
// `first` is a pixel offset, `base` is a uint offset; bits is 2, 4 or 8.
float packedCoverage(vec2 point,ivec2 size,uint base,uint first,uint stride,uint bits){
 ivec2 q=ivec2(floor(point));
 if(any(lessThanEqual(size,ivec2(0)))||any(lessThan(q,ivec2(-1)))||any(greaterThanEqual(q,size)))return 0.0;
 ivec4 x=ivec4(q.x,q.x+1,q.x,q.x+1),y=ivec4(q.y,q.y,q.y+1,q.y+1);
 uvec4 pixel=uvec4(clamp(y,ivec4(0),ivec4(size.y-1)))*stride+
             uvec4(clamp(x,ivec4(0),ivec4(size.x-1)))+first;
 uint shift=bits==2u?4u:bits==4u?3u:2u,mask=(1u<<bits)-1u;
 uvec4 word=(pixel>>shift)+base;
 // Both title masks continue after the icon and catalog metadata.
 if(bits==4u&&(stride==1024u||stride==1408u))word+=uvec4(greaterThanEqual(pixel,uvec4(65536u)))*10240u;
 uvec4 value=uvec4(c.atlas[word.x],c.atlas[word.y],c.atlas[word.z],c.atlas[word.w]);
 vec4 taps=vec4((value>>((pixel&((1u<<shift)-1u))*bits))&mask)/float(mask);
 taps=mix(vec4(0),taps,greaterThanEqual(x,ivec4(0)));
 taps=mix(vec4(0),taps,lessThan(x,ivec4(size.x)));
 taps=mix(vec4(0),taps,greaterThanEqual(y,ivec4(0)));
 taps=mix(vec4(0),taps,lessThan(y,ivec4(size.y)));
 vec2 f=fract(point);
 return mix(mix(taps.x,taps.y,f.x),mix(taps.z,taps.w,f.x),f.y);
}
