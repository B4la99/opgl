#version 330 core
// Beispiel fuer einen eigenen Shader: Cel-Shading mit Kontur. Nutzt dieselben Uniforms wie pbr,
// ein Material waehlt ihn mit  shader = toon  und stellt ihn mit [params] ein.
#include "tonemap.glsl"
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D u_albedo;
uniform vec4 uColor;
uniform vec3 uCamPos;
uniform float uExposure;
uniform int uTonemap;
uniform vec3 uLightColor[8];
uniform vec3 uLightDir[8];
uniform int uLightType[8];
uniform int uNumLights;
uniform float u_steps;     // [params] steps = 3
uniform float u_outline;   // [params] outline = 0.25

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorld);
    vec3 base = (texture(u_albedo, vUv) * uColor).rgb;
    float light = 0.15;
    for (int i = 0; i < uNumLights; ++i)
        if (uLightType[i] == 0) light += max(dot(N, -uLightDir[i]), 0.0) * 0.4;
    float steps = max(u_steps, 1.0);
    light = floor(light * steps + 0.5) / steps;
    float rim = 1.0 - smoothstep(0.0, max(u_outline, 0.01), dot(N, V));
    vec3 col = base * (0.3 + light * 1.4);
    col = mix(col, vec3(0.0), rim);
    FragColor = vec4(linearToScreen(col, uExposure, uTonemap), 1.0);
}
