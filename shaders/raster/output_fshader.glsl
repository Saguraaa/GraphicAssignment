#version 330 core
#include "../common/daylight.glsl"
uniform sampler2D sceneColor;
uniform sampler2DArray attributes;
uniform mat4 worldFromClip;
uniform vec3 eye, toSun;
uniform float sunPower,skyPower,shadowLift;
uniform bool studio, prompt;
uniform bool componentOnly,withGI;
uniform vec4 studioFloor; // xyz 接收面中心，w 检视半径。零表示无接收面。
uniform mat4 studioSun;
uniform sampler2DArray studioTransmission;
uniform int studioLayer;
uniform bool floorShadow;
in vec2 uv;
out vec4 result;

// 检视时从相机射线求与水平面的交点。在高斯后方合成，无需额外地板贴图。
vec3 backdrop(vec3 ray) {
    vec3 base=vec3(.005,.007,.01);
    if(studioFloor.w<=0.0) return base;
    vec3 background=mix(vec3(.029,.043,.062),vec3(.009,.014,.025),smoothstep(.18,1.,uv.y));
    if(withGI) return background*skyPower;
    if(ray.y>=-.001) return background*skyPower;
    vec3 p=eye+ray*((studioFloor.y-eye.y)/ray.y);
    vec2 local=(p.xz-studioFloor.xz)/studioFloor.w;
    float spot=exp(-.28*dot(local,local));
    float light=1.;
    if(floorShadow && spot>.002) {
        vec2 st=(studioSun*vec4(p,1.)).xy*.5+.5;
        vec2 pixel=1.35/vec2(textureSize(studioTransmission,0).xy);
        light=0.;
        for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
            light+=textureLod(studioTransmission,vec3(st+vec2(x,y)*pixel,float(studioLayer)),0.).r/9.;
    }
    return skyPower*background+spot*(skyPower*vec3(.014,.022,.032)+light*(sunPower*.25)*vec3(.119,.137,.155));
}

// Restore two bands of local luma contrast in the interior of an opaque
// splat region only. The linear GI and all component readbacks are unchanged.
vec3 detail(vec3 rgb) {
    ivec2 p=ivec2(gl_FragCoord.xy);
    ivec2 size=textureSize(sceneColor,0);
    float amount=smoothstep(.85,.995,texelFetch(attributes,ivec3(p,1),0).a);
    if(amount<=0.) return rgb;
    float l=dot(rgb,vec3(.2126,.7152,.0722));
    float correction=0.;
    for(int scale=0;scale<2;++scale) {
        int r=max(1,int((scale==0 ? .0017 : .005)*float(size.y)+.5));
        float residual=0.;
        for(int j=0;j<4;++j) {
            ivec2 d=ivec2((j==0?1:j==1?-1:0),(j==2?1:j==3?-1:0))*r;
            ivec2 q=clamp(p+d,ivec2(0),size-1);
            float a=texelFetch(attributes,ivec3(q,1),0).a;
            float n=dot(texelFetch(sceneColor,q,0).rgb,vec3(.2126,.7152,.0722));
            float diff=(l-n)/(l+n+.036);
            residual+=diff*smoothstep(.87,.995,a)*(1.-smoothstep(.28,.72,abs(diff)));
        }
        correction+=residual*(scale==0 ? .43 : .24);
    }
    return rgb*(1.+amount*clamp(correction,-.20,.18));
}

void main() {
    vec4 farPoint=worldFromClip*vec4(uv*2.0-1.0,1.0,1.0);
    vec3 d=normalize(farPoint.xyz/farPoint.w-eye);
    vec3 sky=mix(vec3(0.71,0.81,0.94),vec3(0.14,0.38,0.72),smoothstep(0.0,0.65,d.y));
    sky*=skyPower*skyTone(d.y);
    float sun=max(dot(toSun,d),0.0);
    sky+=mix(vec3(1.0,.85,.63),vec3(1.,.46,.17),twilight)*sunPower*
         (pow(sun,120.0)*0.10+smoothstep(0.99990,0.99997,sun));
    vec4 s=texture(sceneColor,uv);
    if(withGI && !componentOnly) s.rgb=detail(s.rgb);
    vec3 c=max(vec3(0.0),s.rgb+(componentOnly ? vec3(0.) : (1.0-s.a)*(studio ? backdrop(d) : sky)));
    if(!componentOnly && shadowLift>0.)
        c*=1.+shadowLift/(1.+30.*max(c.r,max(c.g,c.b)));
    // Soft knee only on highlights. Encode exactly once after compositing.
    c = min(c,vec3(0.7))+0.3*(1.0-exp(-max(c-0.7,vec3(0.0))/0.3));
    c = mix(12.92*c,1.055*pow(c,vec3(1.0/2.4))-0.055,step(vec3(0.0031308),c));
    // 仅在交互范围内绘制 F 键轮廓，不使用字体贴图。
    if(prompt) {
        vec2 size=vec2(textureSize(sceneColor,0));
        vec2 p=(uv-vec2(.5,.17))*size/max(1.0,size.y/810.0);
        vec2 q=max(abs(p)-vec2(13),0.0);
        float d=length(q);
        c=mix(c,vec3(.055,.08,.10),.86*(1.0-smoothstep(5.,6.,d)));
        bool glyph=(p.x>=-5. && p.x<=-2. && abs(p.y)<8.) ||
                   (p.x>=-5. && p.x<6. && abs(p.y-6.5)<1.5) ||
                   (p.x>=-5. && p.x<4. && abs(p.y)<1.5);
        if(glyph || (d>=4. && d<5.5)) c=vec3(1.,.97,.89);
    }
    result=vec4(c,1.0);
}
