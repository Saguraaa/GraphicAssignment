#version 330 core
#include "../common/lighting.glsl"

layout(location=0) in uint id;
uniform samplerBuffer dataTex;
uniform vec4 splatMaterial;
uniform bool sunPass;
uniform mat4 sunProjection;
uniform int mode; // 1 SH3, 2 PBR, 3 normal, 4 base color, 5 roughness
uniform vec2 viewport;
uniform mat4 model, view, projection;
uniform mat3 normalMatrix;
uniform vec3 eyePly;
out vec2 local;
flat out vec4 tint;
flat out vec3 materialNormal;
flat out float thickness;
flat out vec4 materialBase;
noperspective out float surfaceDepth;

// Quaternion stored as wxyz. The three columns are local principal axes.
mat3 rotation(vec4 q) {
    float w=q.x,x=q.y,y=q.z,z=q.w;
    return mat3(1.0-2.0*(y*y+z*z),2.0*(x*y+w*z),2.0*(x*z-w*y),
                2.0*(x*y-w*z),1.0-2.0*(x*x+z*z),2.0*(y*z+w*x),
                2.0*(x*z+w*y),2.0*(y*z-w*x),1.0-2.0*(x*x+y*y));
}

vec3 SH3(int offset, vec3 d) {
    float x=d.x, y=d.y, z=d.z, xx=x*x, yy=y*y, zz=z*z;
    float sh[16]=float[16](
        0.28209479,-0.48860251*y,0.48860251*z,-0.48860251*x,
        1.09254843*x*y,-1.09254843*y*z,0.31539156*(2.0*zz-xx-yy),
        -1.09254843*x*z,0.54627422*(xx-yy),
        -0.59004359*y*(3.0*xx-yy),2.89061144*x*y*z,-0.45704580*y*(4.0*zz-xx-yy),
        0.37317633*z*(2.0*zz-3.0*xx-3.0*yy),-0.45704580*x*(4.0*zz-xx-yy),
        1.44530572*z*(xx-yy),-0.59004359*x*(xx-3.0*yy));
    vec3 c=vec3(0.5);
    for(int i=0;i<16;++i) c += sh[i]*texelFetch(dataTex,offset+i).rgb;
    // SH encodes the original SDR photographs. Decode for linear alpha blending.
    c=clamp(c,0.0,1.0);
    return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),c));
}

void main() {
    int i = (sunPass ? gl_InstanceID : int(id))*(mode==1 ? 19 : 5);
    vec4 p = texelFetch(dataTex,i);
    vec4 world = model*vec4(p.xyz,1.0);
    vec4 center = sunPass ? sunProjection*world : view*world;
    vec4 clip = sunPass ? center : projection*center;
    if (clip.w <= 0.0 || abs(clip.z)>clip.w || p.w < 1.0/255.0) {
        gl_Position=vec4(2.0,2.0,2.0,1.0);
        return;
    }

    // A = viewLinear * modelLinear * R * S. Project covariance as (J A)(J A)^T.
    vec3 sigma = texelFetch(dataTex,i+1).xyz;
    mat3 axes=mat3(model)*rotation(texelFetch(dataTex,i+2));
    mat3 A = mat3(sunPass ? sunProjection : view)*axes;
    vec2 scale = 0.5*viewport;
    vec2 slope=vec2(0.0);
    if(!sunPass) {
        vec2 focal=vec2(projection[0][0],projection[1][1]);
        scale*=focal/clip.w;
        // 仅限制视锥外的投影导数，避免近裁面旁的离屏高斯拉成横跨墙面的色带。
        vec2 limit=1.3/focal;
        slope=clamp(center.xy/clip.w,-limit,limit);
    }
    vec3 jx = vec3(1.0,0.0,slope.x)*scale.x;
    vec3 jy = vec3(0.0,1.0,slope.y)*scale.y;
    vec3 u=(jx*A)*sigma, v=(jy*A)*sigma;
    float xx=dot(u,u),b=dot(u,v),yy=dot(v,v);
    float a=xx+.30,c=yy+.30;
    // Limit the extra opacity introduced by subpixel dilation on very long
    // projected slivers. Compute the raw determinant without cancellation.
    vec3 ax=cross(u,v);
    float det=dot(ax,ax);
    float mass=sqrt(det/(det+.30*(xx+yy)+.09));
    float major2=.5*(xx+yy+length(vec2(xx-yy,2.*b)));
    float minor2=det/max(major2,1.e-12);
    float sliver=smoothstep(20.,144.,major2/(minor2+.30))*smoothstep(1.,9.,major2);
    p.w*=mix(1.,max(.18,mass),sliver);
    float radius=sqrt(clamp(2.*log(max(1.,255.*p.w)),0.,9.));
    // The screen-aligned ellipse box contains the entire surviving footprint.
    if(p.w<1./255. || any(greaterThan(abs(clip.xy),clip.w*(1.+2.*radius*sqrt(vec2(a,c))/viewport)))) {
        gl_Position=vec4(2.,2.,2.,1.);
        return;
    }
    // Cholesky factor maps the unit disk onto the Gaussian ellipse.
    float l00=sqrt(a), l10=b/l00, l11=sqrt(max(c-l10*l10,0.00001));
    // Circumscribe the 3-sigma disk rather than cutting off the tails. The
    // Cholesky factor maps this *entire* disk to the same projected ellipse.
    const float s=1.732050808;
    const vec2 hex[6]=vec2[6](vec2(3.,s),vec2(0,2.*s),vec2(-3.,s),
                               vec2(-3.,-s),vec2(0,-2.*s),vec2(3.,-s));
    vec2 corner=vec2(gl_VertexID & 1,gl_VertexID >> 1)*2.0-1.0;
    local=giRaster && !sunPass ? hex[gl_VertexID]*(radius/3.) : corner*radius;
    vec2 offset=mat2(l00,l10,0.0,l11)*local;
    clip.xy += 2.0*offset/viewport*clip.w;
    gl_Position=clip;
    if (sunPass) { tint=vec4(0.0,0.0,0.0,p.w); return; }

    // Conditional mean along the camera ray. For a Gaussian the max-response
    // depth is affine in orthographically projected film coordinates.
    vec3 zAxis=vec3(A[0].z,A[1].z,A[2].z)*sigma;
    vec2 gradient=mat2(c,-b,-b,a)*vec2(dot(zAxis,u),dot(zAxis,v))/max(a*c-b*b,1.e-8);
    surfaceDepth=max(.001,-center.z-dot(gradient,offset));
    if(giRaster) gl_Position.z=projection[2].z*(-clip.w)+projection[3].z*clip.w/surfaceDepth;

    vec3 color;
    if (mode==1) {
        color=SH3(i+3,normalize(p.xyz-eyePly));
    } else {
        vec3 N=normalize(normalMatrix * texelFetch(dataTex,i+3).xyz);
        vec4 mat=texelFetch(dataTex,i+4);
        if(giRaster) {
            mat.rgb=clamp(mat.rgb*splatMaterial.rgb,0.,1.);
            if(splatMaterial.a>=0.) mat.a=clamp(splatMaterial.a,.045,1.);
        }
        // Store physical support along the learned surface normal. Its world
        // length is independent of the distance between the camera and model.
        vec3 along=(N*axes)*sigma;
        thickness=length(along);
        materialNormal=N;
        materialBase=mat;
        if (mode==3) color=0.5*N+0.5;
        else if (mode==4) color=mat.rgb;
        else if (mode==5) color=vec3(mat.w);
        else color=illuminate(world.xyz,N,mat.rgb,mat.w,0.0,0.00009,1.0);
    }
    tint=vec4(color,p.w);
}
