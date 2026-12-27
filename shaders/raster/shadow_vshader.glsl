#version 330 core
// Forward the original UV so the depth pass respects the same leaf mask as the color pass.
layout(location = 0) in vec3 position;
layout(location=5) in vec2 uv;
out vec2 texCoord;
uniform mat4 lightClipFromLocal;

void main() {
    texCoord=uv;
    gl_Position = lightClipFromLocal * vec4(position, 1.0);
}
