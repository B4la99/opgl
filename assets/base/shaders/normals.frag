#version 330 core
// Debug: Normalen als Farbe (x,y,z -> r,g,b). Gut, um Geometrie zu pruefen.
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
    vec3 col = normalize(vNormal) * 0.5 + 0.5;
    float a = uColor.a;
    FragColor = vec4(linearToScreen(col, 1.0, uTonemap == 2 ? 2 : 0), a);
}
