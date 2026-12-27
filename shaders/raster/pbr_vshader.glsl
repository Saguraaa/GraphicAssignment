#version 330 core
// Apply per-instance placement and wind only to grass, keeping other model transforms fixed.
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in vec2 roughMetal;
layout(location=4) in float finish;
layout(location=5) in vec2 uv;
layout(location=6) in vec4 tangent;
layout(location=7) in vec4 placement;
uniform bool isTuft;
uniform float windTime;
uniform mat4 viewProjection,model;
uniform mat3 normalMatrix;
uniform float handedness;
out vec3 P,N,base;
out vec2 material,texCoord;
out vec4 T;
flat out int surface;
void main() {
    P=(model*vec4(position,1.0)).xyz;
    N=normalMatrix*normal;
    T=vec4(mat3(model)*tangent.xyz,tangent.w*handedness);
    texCoord=uv;
    base=color; material=roughMetal;
    surface=int(finish);
    if(isTuft) {
        float a=placement.z;
        mat2 spin=mat2(cos(a),sin(a),-sin(a),cos(a));
        float t=clamp(1.0-uv.y,0.0,1.0);
        vec3 local=position*placement.w;
        local.xz=spin*local.xz+placement.xy;
        local.y-=0.004;
        float gust=sin(dot(local.xz,vec2(2.9,1.7))-2.7*windTime)
                  +0.38*sin(dot(local.xz,vec2(6.1,-3.0))-4.1*windTime+a);
        local.xz+=vec2(0.014,0.006)*gust*t*t*placement.w;
        P=(model*vec4(local,1)).xyz;
        N=normalMatrix*vec3((spin*normal.xz).x,normal.y,(spin*normal.xz).y);
        texCoord=local.xz/1.35;
        float hue=fract(uv.x*37.0+a);
        base=mix(vec3(.36,.42,.28),vec3(1.33,1.45,.88),t)
             *mix(vec3(.72,1.02,.78),vec3(1.24,1.03,.96),hue);
        surface=5;
    }
    gl_Position = viewProjection * vec4(P,1.0);
}
