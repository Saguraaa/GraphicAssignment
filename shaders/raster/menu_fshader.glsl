#version 330 core
// Antialias the rounded menu boundary independently of the glyph atlas.
uniform sampler2D atlas;
in vec2 uv,local;
flat in vec2 halfSize;
flat in vec4 color;
flat in float radius;
out vec4 result;
void main() {
    vec2 delta=abs(local)-halfSize+radius;
    float distanceToEdge=length(max(delta,0.))+min(max(delta.x,delta.y),0.)-radius;
    float cover=clamp(.5-distanceToEdge/max(.001,fwidth(distanceToEdge)),0.,1.);
    vec4 texel=texture(atlas,uv,-.75);
    if(uv.y<.5) texel.a=clamp((texel.a-.055)*1.19,0.,1.);
    result=color*vec4(texel.rgb,texel.a*cover);
}
