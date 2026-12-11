#version 330 core
// Schachbrett aus den UVs. Params: scale (Felder je UV-Einheit), color_a, color_b (linear).
uniform float u_scale;
uniform vec3 u_color_a;
uniform vec3 u_color_b;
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
    vec2 g = floor(vUv * u_scale);
    float k = mod(g.x + g.y, 2.0);
    vec3 col = mix(u_color_a, u_color_b, k) * uColor.rgb + uEmissive;
    float a = uColor.a;
    FragColor = vec4(linearToScreen(col, 1.0, uTonemap == 2 ? 2 : 0), a);
}
