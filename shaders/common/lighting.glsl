// Linear radiance in world space. L points from a surface to the sun.
#include "daylight.glsl"
uniform vec3 eye, toSun, sunEnergy;
uniform float skyPower;
uniform sampler2DShadow shadowMap,playerMap;
uniform sampler2DArrayShadow proxyMap;
uniform sampler2DArray transmission;
uniform mat4 lightMatrix,playerMatrix;
uniform bool campusShadow,playerShadow,gaussianShadow;
uniform bool giRaster;
uniform int splatCount,isolatedLayer;
uniform mat4 splatMatrices[16];
uniform vec2 splatReceivers[16];
const float PI = 3.14159265;

float pcf(sampler2DShadow map, vec3 uvz, float bias) {
    float edge = max(abs(uvz.x - 0.5),abs(uvz.y - 0.5));
    if (edge >= 0.5 || uvz.z <= 0.0 || uvz.z >= 1.0) return 1.0;
    vec2 pixel = 1.0 / vec2(textureSize(map,0));
    float z = uvz.z - bias;
    float lit = 0.0;
    for(int y=-1;y<=1;++y)
        for(int x=-1;x<=1;++x)
            lit += textureLod(map,vec3(uvz.xy + vec2(x,y)*pixel,z),0.0);
    return mix(lit / 9.0,1.0,smoothstep(0.43,0.5,edge));
}

float visibility(vec3 point, float nl, float extraBias) {
    float campus = 1.0;
    if (campusShadow) {
        vec3 uvz = (lightMatrix * vec4(point,1.0)).xyz * 0.5 + 0.5;
        campus = pcf(shadowMap,uvz,0.000035+0.00013*(1.0-nl));
    }
    if (playerShadow) {
        vec3 actor = (playerMatrix * vec4(point,1.0)).xyz * 0.5 + 0.5;
        campus *= pcf(playerMap,actor,0.000012+0.000025*(1.0-nl));
    }
    for(int i=0;i<splatCount;++i) {
        if(isolatedLayer>=0 && i!=isolatedLayer) continue;
        vec3 art=(splatMatrices[i]*vec4(point,1.0)).xyz*0.5+0.5;
        if(any(lessThan(art,vec3(0))) || any(greaterThan(art,vec3(1)))) continue;
        // 只有位于整个物体下方的网格才能使用沿光线累乘的透射率。
        if(gaussianShadow && extraBias==0.0 && point.y<=splatReceivers[i].x+0.0001) {
            campus*=textureLod(transmission,vec3(art.xy,float(i)),0.0).r;
        } else if(!giRaster && splatReceivers[i].y>0.0) {
            vec2 pixel=1.0/vec2(textureSize(proxyMap,0).xy);
            float lit=0.0;
            for(int y=-1;y<=1;++y)
                for(int x=-1;x<=1;++x)
                    lit+=texture(proxyMap,vec4(art.xy+vec2(x,y)*pixel,float(i),art.z-0.000025-extraBias));
            campus*=lit/9.0;
        }
    }
    return campus;
}

vec3 illuminate(vec3 P, vec3 N, vec3 base, float roughness, float metallic, float extraBias, float ao) {
    vec3 V = normalize(eye-P);
    float nv = max(dot(N,V),0.001);
    float nl = max(dot(N,toSun),0.0);
    vec3 F0 = mix(vec3(0.04),base,metallic);
    vec3 ambient = mix(vec3(0.23,0.19,0.155),vec3(0.32,0.41,0.54),0.5+0.5*N.y);
    vec3 color = giRaster ? vec3(0.0) : skyPower * skyTone(N.y) * ao * ambient * mix(base, F0 * 0.8, metallic);
    if (nl <= 0.0 || sunEnergy.r <= 0.0) return color;
    vec3 H = normalize(toSun+V);
    float nh = max(dot(N,H),0.0), vh = max(dot(V,H),0.0);
    float a = max(roughness*roughness,0.012);
    float a2 = a*a, t = nh*nh*(a2-1.0)+1.0;
    float D = a2 / (PI*t*t);
    float k = (roughness+1.0)*(roughness+1.0)/8.0;
    float vis = 0.25 / (mix(nv,1.0,k)*mix(nl,1.0,k));
    vec3 F = F0+(1.0-F0)*pow(max(1.0-vh,0.0),5.0);
    vec3 brdf = (1.0-F)*(1.0-metallic)*base/PI + D*vis*F;
    return color + brdf * nl * sunEnergy * visibility(P,nl,extraBias);
}
