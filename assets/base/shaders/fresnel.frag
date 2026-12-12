#version 330 core
// Leuchtender Rand (Hologramm/Geist): Rand hell, Mitte durchsichtig. Params: power (Schaerfe), strength, Farbe = color.
uniform float u_power;
uniform float u_strength;
#include "tonemap.glsl"
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;
uniform vec4 uColor;
uniform vec3 uEmissive;
uniform vec3 uCamPos;
uniform int uTonemap;
void main() {
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCamPos - vWorld);
    if (!gl_FrontFacing) n = -n;
    float f = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), u_power);
    vec3 col = uColor.rgb * u_strength * f + uEmissive;
    float a = clamp(f * uColor.a, 0.0, 1.0);
    FragColor = vec4(linearToScreen(col, 1.0, uTonemap == 2 ? 2 : 0), a);
}
