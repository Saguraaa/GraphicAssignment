#version 330 core
// Evaluate the ellipse in standard-deviation units and premultiply every output by alpha.
in vec2 local;
flat in vec4 tint;
flat in vec3 materialNormal;
flat in float thickness;
flat in vec4 materialBase;
noperspective in float surfaceDepth;
layout(location=0) out vec4 result;
layout(location=1) out vec4 giNormal;
layout(location=2) out vec4 giBase;
layout(location=3) out vec4 giParams;
void main() {
    float d2=dot(local,local);
    float alpha=min(0.99,tint.a*exp(-0.5*d2));
    if (d2>9.0 || alpha<1.0/255.0) discard;
    result=vec4(tint.rgb*alpha,alpha);
    giNormal=vec4(materialNormal*alpha,alpha);
    giBase=vec4(materialBase.rgb*alpha,alpha);
    // All MRTs must use identical alpha for premultiplied over. The
    // dielectric cloud does not use the mesh metallic slot.
    giParams=vec4(surfaceDepth,materialBase.w,thickness,1.)*alpha;
}
