#version 330 core
// Farbverlauf nach Welt-Hoehe. Params: color_a (unten), color_b (oben), y0, y1.
uniform vec3 u_color_a;
uniform vec3 u_color_b;
uniform float u_y0;
uniform float u_y1;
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
    float t = clamp((vWorld.y - u_y0) / max(u_y1 - u_y0, 0.0001), 0.0, 1.0);
    vec3 col = mix(u_color_a, u_color_b, t) * uColor.rgb + uEmissive;
    float a = uColor.a;
    FragColor = vec4(linearToScreen(col, 1.0, uTonemap == 2 ? 2 : 0), a);
}
