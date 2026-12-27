// Opaque triangles and semi-transparent ellipsoids participate in the SAME
// closest-hit query. An accepted stochastic hit already carries the factor
// T * alpha in its probability. Multiplying by alpha again would lose energy.
#include "gi_emitters.glsl"
layout(binding=9) uniform sampler2DArray lightGrid;
struct Node { vec3 lo; uint leaf; vec3 hi; uint end; };
struct Instance { mat4 worldToLocal; uvec4 range; };
struct Tri { vec4 p,e1,e2,st,diffuse; };
struct Splat { vec4 p,x,y,z,base; };
layout(std430,binding=0) readonly buffer BottomBVH { Node bottom[]; };
layout(std430,binding=1) readonly buffer Triangles { Tri tris[]; };
layout(std430,binding=2) readonly buffer Ellipsoids { Splat splats[]; };
layout(std430,binding=3) readonly buffer TopBVH { Node top[]; };
layout(std430,binding=4) readonly buffer Instances { Instance objects[]; };
layout(binding=4) uniform sampler2DArray surfaceAtlas;
uniform int topSize,cloudCount,bounces;
uniform vec3 toSun,sunEnergy,meshReturn,gaussianReturn;
uniform vec4 splatMaterial;
uniform vec3 panelCenter,panelU,panelV,panelRadiance;
uniform bool shadows,gaussianShadow;
uniform float receiverY[16];
uniform bool screenTrace;
uniform mat4 clipFromWorld;
layout(binding=8) uniform sampler2D depthPyramid;

struct Ray { vec3 origin,dir,inv; };
struct Hit { float t; int object; uint primitive; vec2 uv; };
struct Scatter { vec3 P,N,kd; int layer; };

Ray ray(vec3 origin,vec3 dir) {
    return Ray(origin,dir,1./mix(dir,vec3(1.e-20),lessThan(abs(dir),vec3(1.e-20))));
}
bool intersectBox(Ray r,Node n,float tMax) {
    vec3 a=(n.lo-r.origin)*r.inv, b=(n.hi-r.origin)*r.inv;
    vec3 entry=min(a,b),exit=max(a,b);
    return max(0.,max(entry.x,max(entry.y,entry.z)))<=min(tMax,min(exit.x,min(exit.y,exit.z)));
}

void intersectTriangle(Ray r,uint index,int object,inout Hit hit) {
    vec3 e1=tris[index].e1.xyz, e2=tris[index].e2.xyz;
    vec3 q=cross(r.dir,e2);
    float det=dot(e1,q);
    if(abs(det)<1.e-12) return;
    vec3 s=r.origin-tris[index].p.xyz;
    float u=dot(s,q)/det;
    if(u<0. || u>1.) return;
    vec3 h=cross(s,e1);
    float v=dot(r.dir,h)/det;
    if(v<0. || u+v>1.) return;
    float t=dot(e2,h)/det;
    if(t<=.0002 || t>=hit.t) return;
    // Test the actual leaf silhouette before accepting either a closest or a shadow hit.
    Tri tri=tris[index];
    if(tri.diffuse.w<0. && tri.e2.w>=0.) {
        vec2 uv=vec2(tri.p.w,tri.e1.w)+tri.st.xy*u+tri.st.zw*v;
        if(textureLod(surfaceAtlas,vec3(uv,tri.e2.w),0.).a < -tri.diffuse.w) return;
    }
    hit=Hit(t,object,index,vec2(u,v));
}

void intersectSplat(Ray r,uint index,int object,inout Hit hit,uint salt) {
    vec4 p=splats[index].p;
    // One independent uniform per primitive and ray, independent of BVH order.
    float u=float(hash32(salt^index^hash32(uint(object)+1u))>>8)*(1./16777216.);
    if(p.w<=max(u,MIN_ALPHA)) return;
    mat3 invAxes=mat3(splats[index].x.xyz,splats[index].y.xyz,splats[index].z.xyz);
    vec3 delta=r.origin-p.xyz;
    // Recenter before multiplying by inverse scales. Some R3DG splats are
    // almost planar. Computing this in terms of absolute positions is unstable.
    float t0=-dot(r.dir,delta)/dot(r.dir,r.dir);
    vec3 a=(delta+r.dir*t0)*invAxes, b=r.dir*invAxes;
    float dt=-dot(a,b)/max(dot(b,b),1.e-25);
    float t=t0+dt;
    if(t<=.0002 || t>=hit.t) return;
    vec3 closest=a+dt*b;
    float d2=dot(closest,closest);
    if(d2>9.) return;
    float opacity=min(.99,p.w*exp(-.5*d2));
    if(opacity>u && opacity>=MIN_ALPHA) hit=Hit(t,object,index,vec2(0));
}

// The local ray is deliberately NOT normalized. Its parameter is still in
// world metres, even under non-uniform or mirrored instance transforms.
bool visit(Ray world,int object,inout Hit hit,uint salt,bool anyHit) {
    Instance obj=objects[object];
    Ray r=ray((obj.worldToLocal*vec4(world.origin,1)).xyz,mat3(obj.worldToLocal)*world.dir);
    for(uint i=obj.range.x;i<obj.range.y;) {
        Node n=bottom[i];
        if(!intersectBox(r,n,hit.t)) { i=n.end; continue; }
        ++i;
        if(n.leaf==0u) continue;
        uint first=n.leaf>>3,count=n.leaf&7u;
        for(uint k=first;k<first+count;++k) {
            if(obj.range.z!=0u) intersectSplat(r,k,object,hit,salt);
            else intersectTriangle(r,k,object,hit);
            if(anyHit && hit.object!=-1) return true;
        }
    }
    return hit.object!=-1;
}

Hit traceRay(vec3 o,vec3 d,float limit,uint salt,bool anyHit) {
    Ray r=ray(o,d);
    Hit h=Hit(limit,-1,0u,vec2(0));
    if(studio && studioFloor.w>0. && d.y<-.00001) {
        float t=(studioFloor.y-o.y)/d.y;
        vec2 st=(o.xz+t*d.xz-studioFloor.xz)/studioFloor.w;
        if(t>.0002 && t<h.t && dot(st,st)<20.) {
            h=Hit(t,-2,0u,st);
            if(anyHit) return h;
        }
    }
    for(uint i=0u;i<uint(topSize);) {
        Node n=top[i];
        if(!intersectBox(r,n,h.t)) { i=n.end; continue; }
        ++i;
        if(n.leaf==0u) continue;
        int object=int(n.leaf-1u);
        if(anyHit && !gaussianShadow && object<cloudCount) continue;
        if(visit(r,object,h,salt,anyHit) && anyHit) return h;
    }
    return h;
}

// Compound tracing for rays fired from the G-buffer. Skip a cell only while
// its entire ray segment lies in front of its nearest surface. A transparent
// layer, a silhouette or an exit from the screen resumes world-space tracing.
Hit compoundRay(vec3 origin,vec3 d,uint seed,float bias) {
    float advance=0.;
    if(screenTrace) {
        vec4 c=clipFromWorld*vec4(origin,1),v=clipFromWorld*vec4(d,0);
        vec2 A=(c.xy+c.w)*(.5*vec2(resolution)),B=(v.xy+v.w)*(.5*vec2(resolution));
        vec2 signStep=step(vec2(0.),B*c.w-A*v.w);
        float t=0.;
        int level=1;
        for(int k=0;k<18;++k) {
            float z=c.w+t*v.w;
            if(z<.06 || t>min(5.,.4*c.w)) break;
            vec2 uv=(A+t*B)/z;
            if(any(lessThan(uv,vec2(1))) || any(greaterThanEqual(uv,vec2(resolution-1)))) break;
            int span=1<<level;
            ivec2 cell=ivec2(uv)>>level;
            float nearest=texelFetch(depthPyramid,cell,level).x;
            vec2 edge=(vec2(cell)+signStep)*float(span);
            vec2 crossing=(edge*c.w-A)/(B-edge*v.w+vec2(1.e-12));
            float next=min(crossing.x>t ? crossing.x : 500.,crossing.y>t ? crossing.y : 500.);
            if(next>5.) break;
            float endZ=c.w+next*v.w;
            float thickness=max(.003,.0018*z);
            if(max(z,endZ)+thickness<nearest) {
                advance=next;
                t=next+.00003;
                level=min(5,level+1);
                continue;
            }
            if(level>0) { --level; continue; }
            // A depth match must be a front-facing opaque surface. Ambiguous
            // hits are left to the BVH, including first-pixel self hits.
            if(t>bias*2. && min(z,endZ)-thickness<nearest && max(z,endZ)+thickness>=nearest) {
                ivec2 p=ivec2(uv);
                float opacity=texelFetch(normalBuffer,ivec3(p,1),0).a;
                int layer=opacity>=.999 ? 1 : 0;
                if(layer==0 && opacity>=MIN_ALPHA) break;
                Surface s=readSurface(p,layer);
                if(s.alpha>=.999 && dot(s.N,d)<-.16 && abs(s.z-nearest)<thickness) {
                    float hit=dot(s.P-origin,s.N)/dot(s.N,d);
                    if(hit>bias*2. && hit>=t-thickness && hit<=next+thickness)
                        return Hit(hit,-3,uint(layer),vec2(p));
                }
            }
            break;
        }
    }
    // Keep a guard band for imperfect depth interpolation at silhouettes.
    advance=max(0.,advance-bias*2.);
    Hit h=traceRay(origin+d*advance,d,500.-advance,seed,false);
    h.t+=advance;
    return h;
}

Scatter scatterAt(Hit h,vec3 origin,vec3 d) {
    Scatter s;
    s.P=origin+h.t*d;
    if(h.object==-3) {
        s.layer=int(h.primitive);
        ivec2 pixel=ivec2(h.uv);
        Surface g=readSurface(pixel,s.layer);
        s.N=g.N;
        s.kd=diffuseWeight(g.base*(s.layer!=0 ? gaussianReturn : meshReturn),g.metal);
        return s;
    }
    if(h.object==-2) {
        s.N=vec3(0,1,0);
        s.kd=diffuseWeight(vec3(.15,.18,.22),0.)*meshReturn*exp(-.28*dot(h.uv,h.uv));
        s.layer=0;
        return s;
    }
    Instance obj=objects[h.object];
    s.layer=int(obj.range.z);
    vec3 n;
    if(s.layer==1) {
        Splat g=splats[h.primitive];
        n=vec3(g.x.w,g.y.w,g.z.w);
        s.kd=diffuseWeight(clamp(g.base.xyz*splatMaterial.rgb,0.,1.)*gaussianReturn,0.);
    } else {
        Tri t=tris[h.primitive];
        n=cross(t.e1.xyz,t.e2.xyz);
        vec2 uv=vec2(t.p.w,t.e1.w)+t.st.xy*h.uv.x+t.st.zw*h.uv.y;
        vec4 texel=t.e2.w<0. ? vec4(1.) : textureLod(surfaceAtlas,vec3(uv,t.e2.w),clamp(log2(max(.1,h.t)*.75),0.,5.));
        s.kd=diffuseWeight(t.diffuse.rgb*texel.rgb*meshReturn,t.diffuse.w<0. ? 0. : 1.-texel.a);
    }
    n=safeNormal(n*mat3(obj.worldToLocal));
    s.N=dot(n,d)>0. ? -n : n;
    return s;
}

// Single rectangular emitter with uniform area sampling, including the
// area-to-solid-angle Jacobian. Two-sided for use as a portable studio panel.
vec3 panelSample(vec3 P,vec3 N,inout uint seed,out vec3 d,out float distance) {
    float x=2.*random(seed)-1.,y=2.*random(seed)-1.;
    vec3 axis=cross(panelU,panelV);
    vec3 delta=panelCenter+x*panelU+y*panelV-P;
    distance=max(.001,length(delta));
    d=delta/distance;
    return panelRadiance*(4.*abs(dot(axis,d))*max(0.,dot(d,N))/sq(distance));
}

// A second, per-surface reservoir chooses one direction to shadow. We
// evaluate the diffuse and glossy BRDF only after correcting its probability.
struct LightSample { vec3 d,power; float distance; };
float luminance(vec3 v) { return dot(v,vec3(.2126,.7152,.0722)); }
void consider(inout LightSample best,inout float total,LightSample c,inout uint seed) {
    float weight=luminance(c.power);
    total+=weight;
    if(weight>0. && random(seed)*total<weight) best=c;
}

// Treat each small lamp as a finite source at all path lengths. Sampling
// one tiny triangle with a large reciprocal PDF produces bright probe blocks.
bool lampSample(int i,vec3 P,vec3 N,out LightSample lamp,out float variance) {
    int k=3*lightCount+4*i;
    vec4 center=lightData[k];
    vec3 delta=center.xyz-P;
    float r2=dot(delta,delta);
    if(r2>=100. || dot(N,delta)<-.24) return false;
    vec4 x=lightData[k+1],y=lightData[k+2],z=lightData[k+3];
    mat3 axes=mat3(x.xyz,y.xyz,z.xyz);
    vec3 halfSize=vec3(x.w,y.w,z.w);
    vec3 local=delta*axes;
    vec3 faceDist=abs(local)-halfSize;
    vec3 area=4.*halfSize.yzx*halfSize.zxy;
    vec3 faceR2=max(vec3(.000001),vec3(r2)-halfSize*(2.*abs(local)-halfSize));
    vec3 invR=inversesqrt(faceR2);
    vec3 cosine=max(vec3(0.),(dot(N,delta)-sign(local)*halfSize*(N*axes))*invR);
    vec3 weights=area*max(vec3(0.),faceDist)*invR*cosine/(faceR2+area/PI);
    // Caps are occluders on the path lights. Only their four sides emit.
    if(center.w>.5) weights.y=0.;
    float w=dot(weights,vec3(1.));
    float power=lampPower*w*(1.-smoothstep(42.25,100.,r2));
    if(power<=.00012) return false;
    power*=smoothstep(.00012,.00075,power);
    vec3 offset=sign(local)*halfSize;
    vec3 L=safeNormal(delta-axes*(offset*(weights/w)));
    // Stop at the hull, even when the weighted centroid is inside the box.
    vec3 d=L*axes;
    bvec3 parallel=lessThan(abs(d),vec3(1.e-10));
    vec3 enter=(local-sign(d)*halfSize)/mix(d,vec3(1.e-10),parallel);
    enter=mix(enter,vec3(-1.),parallel);
    float end=max(enter.x,max(enter.y,enter.z));
    if(end<.001) return false;
    lamp=LightSample(L,lampColor*power,end);
    variance=.064*dot(weights,area/faceR2)/w;
    return true;
}

LightSample selectLight(vec3 P,vec3 N,bool includeSun,inout uint seed) {
    LightSample best=LightSample(toSun,vec3(0),500.);
    if(includeSun) best.power=sunEnergy*max(0.,dot(N,toSun));
    float total=luminance(best.power);
    if(any(greaterThan(panelRadiance,vec3(0)))) {
        LightSample panel;
        panel.power=panelSample(P,N,seed,panel.d,panel.distance);
        consider(best,total,panel,seed);
    }
    for(int i=0;i<fixtureCount;++i) {
        LightSample lamp;
        float unused;
        if(lampSample(i,P,N,lamp,unused)) consider(best,total,lamp,seed);
    }
    if(lightCount>0) {
        ivec3 cell;
        int cascade=0;
        for(;cascade<3;++cascade) {
            cell=ivec3(floor((P-gridCenter(cascade))/cellSize(cascade)))+ivec3(8,4,8);
            if(all(greaterThanEqual(cell,ivec3(0))) && all(lessThan(cell,ivec3(16,8,16)))) break;
        }
        ivec2 texel=gridTexel(clamp(cell,ivec3(0),ivec3(15,7,15)),min(cascade,2));
        vec4 ids=texelFetch(lightGrid,ivec3(texel,0),0);
        vec4 invPdf=texelFetch(lightGrid,ivec3(texel,1),0);
        for(int i=0;i<4;++i) {
            Emitter e=emitterAt(int(ids[i]));
            float u=sqrt(random(seed)),v=random(seed);
            vec3 delta=e.p.xyz+u*((1.-v)*e.e1.xyz+v*e.e2.xyz)-P;
            float dist=max(.001,length(delta));
            vec3 L=delta/dist;
            float geom=max(0.,dot(N,L))*max(0.,dot(-L,cross(e.e1.xyz,e.e2.xyz)))*.5;
            vec3 energy=lampColor*(lampPower*.25*geom*invPdf[i]/sq(dist));
            consider(best,total,LightSample(L,energy,dist),seed);
        }
    }
    best.power*=total/max(1.e-12,luminance(best.power));
    // Unbiased Russian roulette on dim distant lights before shadow traversal.
    // Surviving rays represent the discarded samples via the reciprocal PDF.
    float survival=min(1.,total/.016);
    if(survival<1.) {
        if(random(seed)>=survival) best.power=vec3(0.);
        else best.power/=max(1.e-9,survival);
    }
    return best;
}

vec3 outgoing(Scatter s,inout uint seed) {
    float bias=s.layer==1 ? .012 : .0025;
    vec3 o=s.P+bias*s.N;
    LightSample source=selectLight(o,s.N,true,seed);
    if(shadows && luminance(source.power)>0. &&
       traceRay(o,source.d,source.distance-.001,hash32(seed+829u),true).object!=-1)
        return vec3(0);
    // Emissive triangles are explicitly sampled at the previous vertex.
    // Adding emitted radiance at a random BSDF hit too would count it twice.
    return s.kd*source.power/PI;
}
