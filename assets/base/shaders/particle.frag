#version 330 core
#include "tonemap.glsl"
in vec2 vUv;
in vec4 vColor;
out vec4 FragColor;
uniform sampler2D uTex;
uniform int uHasTex;
uniform float uExposure;
uniform int uTonemap;
void main() {
    vec4 c = vColor;
    if (uHasTex != 0) {
        c *= texture(uTex, vUv);
    } else {
        float d = length(vUv - 0.5) * 2.0;   // weicher runder Fleck
        c.a *= clamp(1.0 - d, 0.0, 1.0);
        c.a *= c.a;
    }
    FragColor = vec4(linearToScreen(c.rgb, uExposure, uTonemap), c.a);
}
