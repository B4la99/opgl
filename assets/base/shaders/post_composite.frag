#version 330 core
#include "tonemap.glsl"
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uScene;
uniform sampler2D uBloom0;
uniform sampler2D uBloom1;
uniform float uBloomStrength;
uniform float uExposure;
uniform int uTonemap;
uniform float uVignette;
void main() {
    vec3 c = texture(uScene, vUv).rgb;
    if (any(isnan(c)) || any(isinf(c))) c = vec3(0.0);
    c = min(c, vec3(1000.0));
    if (uBloomStrength > 0.0) c += (texture(uBloom0, vUv).rgb + texture(uBloom1, vUv).rgb) * uBloomStrength;
    vec3 outc = linearToScreen(c, uExposure, uTonemap);
    vec2 d = vUv - 0.5;
    outc *= 1.0 - uVignette * smoothstep(0.25, 0.85, dot(d, d) * 2.0);
    FragColor = vec4(outc, 1.0);
}
