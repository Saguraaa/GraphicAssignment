// World-space inputs shared by the probe, reflection and reconstruction passes.
#include "../common/daylight.glsl"
layout(binding=0) uniform sampler2DArray normalBuffer;
layout(binding=1) uniform sampler2DArray baseBuffer;
layout(binding=2) uniform sampler2DArray paramBuffer;
layout(binding=3) uniform sampler2DArray directBuffer;

uniform ivec2 resolution,probeSize;
uniform int spacing,phase,giView,sampleStride,previousStride,directionCount;
ivec2 lightingPixel(ivec2 q) { return min(q*sampleStride+(sampleStride-1)/2,resolution-1); }
uniform vec3 eye;
uniform mat3 viewRays;
uniform mat4 previousVP;
uniform vec4 studioFloor;
uniform bool studio,canReuse,changingSky;
uniform float environment;
const float PI=3.14159265359;
const float MIN_ALPHA=1./255.;

float saturate(float x) { return clamp(x,0.,1.); }
float sq(float x) { return x*x; }
vec3 safeNormal(vec3 n) { return n*inversesqrt(max(dot(n,n),1.e-15)); }
vec3 cameraRay(ivec2 p) { return viewRays*vec3((vec2(p)+.5)/vec2(resolution)*2.-1.,1.); }

struct Surface {
    vec3 P,N,base;
    float z,rough,metal,ao,alpha,offset;
};

// Only use the gradient when blended normals almost cancel. Pick the closer
// depth on each axis and reject discontinuities on very thin silhouettes.
vec3 reconstructedNormal(ivec2 p,int layer,vec3 ray,float z) {
    vec3 tangents[2];
    for(int axis=0;axis<2;++axis) {
        float best=max(.01,z*.012);
        vec3 tangent=vec3(0);
        for(int sign=-1;sign<=1;sign+=2) {
            ivec2 q=p;
            q[axis]+=sign;
            if(q[axis]<0 || q[axis]>=resolution[axis]) continue;
            float a=texelFetch(normalBuffer,ivec3(q,layer),0).a;
            if(a<.1) continue;
            float depth=texelFetch(paramBuffer,ivec3(q,layer),0).x/a;
            if(abs(depth-z)<best) {
                best=abs(depth-z);
                tangent=(cameraRay(q)*depth-ray*z)*float(sign);
            }
        }
        tangents[axis]=tangent;
    }
    vec3 n=cross(tangents[0],tangents[1]);
    if(dot(n,n)<1.e-18) return -normalize(ray);
    return normalize(dot(n,ray)>0. ? -n : n);
}

Surface readSurface(ivec2 p,int layer) {
    Surface s;
    s.offset=0.;
    s.alpha=0.;
    s.z=0.;
    if(any(lessThan(p,ivec2(0))) || any(greaterThanEqual(p,resolution))) return s;
    vec3 ray=cameraRay(p);
    if(studio && layer==0) {
        if(studioFloor.w<=0. || ray.y>=-.001) return s;
        s.z=(studioFloor.y-eye.y)/ray.y;
        if(s.z<=0.) return s;
        s.P=eye+ray*s.z;
        vec2 delta=(s.P.xz-studioFloor.xz)/studioFloor.w;
        s.alpha=exp(-.28*dot(delta,delta));
        s.N=vec3(0,1,0);
        s.base=vec3(.15,.18,.22);
        s.rough=.75; s.metal=0.; s.ao=1.;
        return s;
    }
    ivec3 i=ivec3(p,layer);
    vec4 n=texelFetch(normalBuffer,i,0);
    if(n.a<MIN_ALPHA) return s;
    vec4 a=texelFetch(paramBuffer,i,0)/n.a;
    s.z=a.x;
    s.P=eye+ray*s.z;
    s.N=dot(n.xyz,n.xyz)<.0225*n.a*n.a ? reconstructedNormal(p,layer,ray,s.z) : normalize(n.xyz);
    s.base=max(vec3(0.),texelFetch(baseBuffer,i,0).rgb/n.a);
    s.rough=clamp(abs(a.y),.045,1.);
    s.metal=layer==0 ? saturate(a.z) : 0.;
    s.ao=layer==0 ? saturate(a.w) : 1.;
    if(layer==1) s.offset=clamp(2.15*a.z+.002,.006,.085);
    s.alpha=saturate(n.a);
    return s;
}

vec3 skyRadiance(vec3 d) {
    // The solar disc is handled by the directional light, never sampled twice.
    float k=smoothstep(-.06,.65,d.y);
    vec3 horizon=studio ? vec3(.46,.48,.52) : vec3(.55,.61,.70);
    vec3 zenith=studio ? vec3(.34,.38,.46) : vec3(.19,.35,.63);
    vec3 lower=studio ? vec3(.09,.105,.13) : vec3(.105,.13,.088);
    return environment*skyTone(d.y)*mix(lower,mix(horizon,zenith,k),smoothstep(-.26,.02,d.y));
}

vec3 diffuseWeight(vec3 c,float metal) { return clamp(c,0.,1.)*(.96*(1.-metal)); }

vec3 specularWeight(vec3 f0,float nv,float rough) {
    // Analytic split-sum fit of the GGX directional albedo.
    vec4 r=rough*vec4(-1.,-.0275,-.572,.022)+vec4(1.,.0425,1.04,-.04);
    float a=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y;
    vec2 ab=vec2(-1.04,1.04)*a+r.zw;
    return clamp(f0*ab.x+ab.y,0.,1.);
}

uint hash32(uint x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}

float random(inout uint state) {
    state=hash32(state+0x9e3779b9u);
    return float(state>>8)*(1./16777216.);
}

mat3 basis(vec3 n) {
    vec3 t=normalize(cross(abs(n.z)<.98 ? vec3(0,0,1) : vec3(1,0,0),n));
    return mat3(t,cross(n,t),n);
}

vec3 cosineDirection(vec3 n,float u,float v) {
    float phi=2.*PI*v;
    return basis(n)*vec3(sqrt(u)*cos(phi),sqrt(u)*sin(phi),sqrt(max(1.-u,0.)));
}

float rayBias(Surface s,int layer) {
    return layer==0 ? clamp(s.z*.00022,.002,.035) : s.offset;
}
