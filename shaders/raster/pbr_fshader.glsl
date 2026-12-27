#version 330 core
#include "../common/lighting.glsl"
in vec3 P,N,base;
in vec2 material,texCoord;
in vec4 T;
flat in int surface;
uniform sampler2D baseColorMap,normalMap,metallicRoughnessMap,aoMap,roughnessMap,metallicMap;
uniform sampler2D heightMap,edgeMap;
uniform float heightTexels,alphaCutoff;
uniform sampler2D opacityMap;
uniform float lampPower;
uniform int meshView;
uniform vec3 colorFactor;
uniform vec4 factors;
uniform int mapMask;
layout(location=0) out vec4 result;
layout(location=1) out vec4 giNormal;
layout(location=2) out vec4 giBase;
layout(location=3) out vec4 giParams;

mat3 tangentFrame(vec3 n) {
    vec3 t=T.xyz;
    float parity=T.w;
    // 没有导出切线时，用相邻片元的世界位置和 UV 估计切线方向。
    vec3 dx=dFdx(P),dy=dFdy(P);
    vec2 du=dFdx(texCoord),dv=dFdy(texCoord);
    if(abs(parity)<0.5) {
        float det=du.x*dv.y-du.y*dv.x;
        if(abs(det)<1e-12) return mat3(vec3(0),vec3(0),n);
        t=(dx*dv.y-dy*du.y)/det;
        vec3 b=(dy*du.x-dx*dv.x)/det;
        parity=dot(cross(n,t),b)<0.0 ? -1.0 : 1.0;
    }
    t-=n*dot(t,n);
    if(dot(t,t)<1e-12) return mat3(vec3(0),vec3(0),n);
    t=normalize(t);
    return mat3(t,cross(n,t)*parity,n);
}

// 用 0.5 作为高度参考面，沿视线寻找第一次交点。只偏移纹理，不改变外轮廓。
vec2 parallaxUV(mat3 basis) {
    vec3 v=transpose(basis)*normalize(eye-P);
    vec2 size=vec2(textureSize(heightMap,0));
    vec2 ray=v.xy/max(v.z,0.18)*heightTexels/size;
    vec2 dx=dFdx(texCoord), dy=dFdy(texCoord);
    float prev=-1.0;
    for(int i=0;i<=20;++i) {
        float depth=float(i)/20.0;
        vec2 coord=clamp(texCoord+(0.5-depth)*ray,0.5/size,1.0-0.5/size);
        float diff=depth+textureGrad(heightMap,coord,dx,dy).r-1.0;
        if(diff>=0.0) {
            if(i>0) depth-=diff/(diff-prev)/20.0;
            return clamp(texCoord+(0.5-depth)*ray,0.5/size,1.0-0.5/size);
        }
        prev=diff;
    }
    return texCoord;
}

void main() {
    float coverage=1.;
    if(alphaCutoff>0.) {
        coverage=(mapMask&512)!=0 ? texture(opacityMap,texCoord).r : texture(baseColorMap,texCoord).a;
        if(coverage<alphaCutoff) discard;
    }
    vec3 normal=normalize(N);
    vec2 st=texCoord;
    if((mapMask&2)!=0 || (meshView==3 && (mapMask&64)!=0)) {
        mat3 basis=tangentFrame(normal);
        if(meshView==3 && (mapMask&64)!=0) st=parallaxUV(basis);
        if((mapMask&2)!=0) {
            vec3 map=textureGrad(normalMap,st,dFdx(texCoord),dFdy(texCoord)).xyz*2.0-1.0;
            map.xy*=factors.z;
            vec3 mapped=basis*map;
            if(dot(mapped,mapped)>1e-12) normal=normalize(mapped);
        }
    }
    if(!gl_FrontFacing) normal=-normal;
    vec3 tint=base*colorFactor;
    vec2 dx=dFdx(texCoord),dy=dFdy(texCoord);
    if(surface==5) {
        normal=normalize(vec3(0,1,0)+normal*.41);
        tint*=textureLod(baseColorMap,st,5.0).rgb;
    } else if((mapMask&1)!=0) tint*=textureGrad(baseColorMap,st,dx,dy).rgb;
    // 蓝花楹原图的透明区为黑色，补偿 mip 过滤对叶缘的压暗。
    if(surface==7) tint/=max(.45,coverage);
    vec2 rm=vec2(1.0);
    if((mapMask&4)!=0) rm=textureGrad(metallicRoughnessMap,st,dx,dy).gb;
    if((mapMask&16)!=0) {
        float value=textureGrad(roughnessMap,st,dx,dy).r;
        rm.x=(mapMask&256)!=0 ? 1.0-value : value;
    }
    if((mapMask&32)!=0) rm.y=textureGrad(metallicMap,st,dx,dy).r;
    rm=clamp(rm*material*factors.xy,0.0,1.0);
    if(surface==4) rm.x=clamp(.13+.64*rm.x,.13,.62);
    // 窗框饰面比抛光金属更粗糙。冠层在远处小于像素，过滤细碎高光。
    if(surface==8) rm.x=.235+.74*rm.x;
    if(surface==7 || surface==9) rm.x=max(rm.x,.68*smoothstep(4.,12.,length(eye-P)));
    float rough=rm.x;
    float ao=1.0;
    if((mapMask&8)!=0) ao=mix(1.0,textureGrad(aoMap,st,dx,dy).r,factors.w);
    // 单通道检查只作用于对应的材质。边缘遮罩不参与 BRDF。
    if(meshView==4 && (mapMask&2)!=0) { result=vec4(0.5*normal+0.5,1); return; }
    if(meshView==5 && (mapMask&16)!=0) { result=vec4(vec3(rough),1); return; }
    if(meshView==6 && (mapMask&8)!=0) { result=vec4(vec3(ao),1); return; }
    if(meshView==7 && (mapMask&64)!=0) { result=vec4(vec3(texture(heightMap,st).r),1); return; }
    if(meshView==8 && (mapMask&128)!=0) { result=vec4(vec3(texture(edgeMap,st).r),1); return; }
    if(surface==2 || surface==5) tint*=vec3(.80,.94,.71);
    giNormal=vec4(normal,1.);
    giBase=vec4(tint,1.);
    giParams=vec4(1./gl_FragCoord.w,surface==6 ? -max(rough,.001) : rough,rm.y,ao);
    vec3 color=illuminate(P,normal,tint,rough,rm.y,0.0,ao);
    if(giRaster) { result=vec4(color,1.); return; }
    if(surface==6) color+=vec3(.77,.65,.48)*lampPower;
    if(surface==4) {
        // Approximate the reflected sky in the opaque curtain wall.
        vec3 R=reflect(normalize(P-eye),normal);
        float fresnel=pow(1.0-max(dot(normalize(eye-P),normal),0.0),4.0);
        vec3 sky=mix(vec3(0.055,0.071,0.06),vec3(0.31,0.49,0.66),smoothstep(-0.06,0.32,R.y));
        color+=skyPower*skyTone(R.y)*sky*(0.19+0.55*fresnel);
    }
    float distanceToEye=length(P-eye);
    float haze=1.0-exp(-0.000017*distanceToEye*distanceToEye);
    result=vec4(mix(color,skyPower*skyTone(0.)*vec3(0.71,0.81,0.94),haze*min(1.,skyPower)),1.0);
}
