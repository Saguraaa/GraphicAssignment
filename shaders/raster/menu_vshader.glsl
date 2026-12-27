#version 330 core
layout(location=0) in vec4 rect;
layout(location=1) in vec4 tint;
layout(location=2) in vec4 region;
layout(location=3) in float corner;
uniform vec4 viewport; // screen origin in px, scale / framebuffer dimensions
out vec2 uv,local;
flat out vec2 halfSize;
flat out vec4 color;
flat out float radius;

void main() {
    vec2 vertex=vec2(gl_VertexID & 1,gl_VertexID >> 1);
    vec2 p=viewport.xy+rect.xy+vertex*rect.zw;
    gl_Position=vec4(p*viewport.zw*vec2(2.,-2.)+vec2(-1.,1.),0.,1.);
    halfSize=rect.zw*.5;
    local=rect.zw*(vertex-.5);
    radius=corner;
    uv=region.xy+region.zw*vertex;
    color=tint;
}
