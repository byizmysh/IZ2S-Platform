#ifndef IZ_APP_SETTINGS_DRAW
#define IZ_APP_SETTINGS_DRAW
// Static labels are packed once by build-labels.py. Never walk per-character
// arrays or compute advances in the card, footer or dialog fragment shader.
float appSettingsText(vec2 p,vec2 origin,uint label,float scale){
 const uint labels=0xf1000u/4u, capacity=0xf000u/4u;
 vec2 q=(p-origin)/scale;
 if(label>=18u||q.x<0.0||q.x>=640.0||q.y<0.0||q.y>=32.0)return 0.0;
 uint meta=c.atlas[labels+label],offset=meta&65535u,width=meta>>16u;
 if(width==0u||width>640u||(width&15u)!=0u||offset<17u||
    offset+width*2u>capacity||q.x>=float(width))return 0.0;
 return packedCoverage(q,ivec2(int(width),32),labels+offset,0u,width,2u);
}
#endif
