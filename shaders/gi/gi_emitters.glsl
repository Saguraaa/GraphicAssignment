struct Emitter { vec4 p,e1,e2; }; // p.w stores world-space triangle area
layout(std430,binding=7) readonly buffer AreaLights { vec4 lightData[]; };
uniform int lightCount,fixtureCount;
Emitter emitterAt(int i) {
    return Emitter(lightData[3*i],lightData[3*i+1],lightData[3*i+2]);
}
uniform float lampPower;
const vec3 lampColor=vec3(.77,.65,.48);

// Three camera-centered cascades of 16 x 8 x 16 cells, from 75 cm to 12 m.
float cellSize(int cascade) { return .75*float(1<<(cascade*2)); }
vec3 gridCenter(int cascade) {
    float size=cellSize(cascade);
    return floor(eye/size)*size;
}
ivec2 gridTexel(ivec3 cell,int cascade) {
    return ivec2(cell.x+16*cell.z,cell.y+8*cascade);
}
