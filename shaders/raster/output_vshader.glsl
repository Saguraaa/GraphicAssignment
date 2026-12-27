#version 330 core
// One oversized triangle covers the viewport without a seam between two triangles.
out vec2 uv;
void main(){
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(2.0*uv-1.0,0.0,1.0);
}
