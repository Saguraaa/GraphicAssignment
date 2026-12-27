// Keep the visible sky, haze, ambient term and traced sky in the same dusk palette.
uniform float twilight;
vec3 skyTone(float altitude) {
    vec3 dusk=mix(vec3(2.1,.84,.38),vec3(.88,.69,.97),smoothstep(-.02,.43,altitude));
    return mix(vec3(1.),dusk,twilight);
}
