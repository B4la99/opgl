#version 330 core
// Leuchtet in der Farbe des Materials, ohne Licht (Leuchtspuren, Debug-Linien).
#include "tonemap.glsl"
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D u_albedo;
uniform vec4 uColor;
uniform vec3 uEmissive;
uniform float uExposure;
uniform int uTonemap;
void main() {
    vec4 c = texture(u_albedo, vUv) * uColor;
    vec3 col = c.rgb + uEmissive;
    FragColor = vec4(linearToScreen(col, 1.0, uTonemap == 2 ? 2 : 0), c.a);
}
