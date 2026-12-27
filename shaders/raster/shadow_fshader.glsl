#version 330 core

// 枝叶的透明区域不能写深度，否则会在地面投出整块叶片卡的阴影。
in vec2 texCoord;
uniform sampler2D opacityMap;
uniform float alphaCutoff;
uniform bool maskInRed;
void main() {
    if(alphaCutoff>0.) {
        vec4 texel=texture(opacityMap,texCoord);
        if((maskInRed ? texel.r : texel.a)<alphaCutoff) discard;
    }
}
