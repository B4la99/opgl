#version 330 core
#include "tonemap.glsl"
in vec2 vNdc;
out vec4 FragColor;
uniform mat4 uInvViewProj;
uniform vec3 uCamPos;
uniform int uSkyMode;          // 0 Verlauf, 1 Farbe, 2 Cubemap
uniform vec3 uSkyTop, uSkyHorizon, uSkyGround, uSkyColor;
uniform samplerCube uSkyCube;
uniform vec3 uSunDir, uSunColor;
uniform float uExposure;
uniform int uTonemap;

void main() {
    vec4 w = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(w.xyz / w.w - uCamPos);
    vec3 col;
    if (uSkyMode == 1) {
        col = uSkyColor;
    } else if (uSkyMode == 2) {
        col = texture(uSkyCube, dir).rgb;
    } else {
        col = dir.y > 0.0 ? mix(uSkyHorizon, uSkyTop, pow(dir.y, 0.5)) : mix(uSkyHorizon, uSkyGround, pow(-dir.y, 0.4));
        float s = max(dot(dir, uSunDir), 0.0);
        col += uSunColor * (pow(s, 600.0) * 12.0 + pow(s, 12.0) * 0.12);
    }
    FragColor = vec4(linearToScreen(col, uSkyMode == 1 ? 1.0 : uExposure, uSkyMode == 1 ? (uTonemap == 2 ? 2 : 0) : uTonemap), 1.0);
}
