#version 450
// A finished picture (sRGB values, times its alpha) onto the swapchain: 0 as it is, 1 linear for an sRGB target,
// 2 HDR10 (PQ, BT.2020), 3 scRGB. "white" is the brightness of white in nits, "at" its left top corner.
layout(set=0,binding=0) uniform sampler2D map;
layout(push_constant) uniform P{int mode;float white;ivec2 at;float alpha;} pc;
layout(location=0) out vec4 color;
vec3 lin(vec3 c){return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(0.04045)));}
void main(){
    vec4 t=texelFetch(map,ivec2(gl_FragCoord.xy)-pc.at,0);
    vec3 c=clamp(t.rgb/max(t.a,0.001),0.0,1.0);
    if(pc.mode==1)c=lin(c);
    else if(pc.mode==2){
        mat3 m=mat3(0.6274,0.0691,0.0164, 0.3293,0.9195,0.0880, 0.0433,0.0114,0.8956);
        vec3 y=pow(clamp(m*lin(c)*pc.white/10000.0,0.0,1.0),vec3(0.1593017578125));
        c=pow((0.8359375+18.8515625*y)/(1.0+18.6875*y),vec3(78.84375));
    } else if(pc.mode==3)c=lin(c)*pc.white/80.0;
    t.a*=pc.alpha;
    color=vec4(c*t.a,t.a);
}
