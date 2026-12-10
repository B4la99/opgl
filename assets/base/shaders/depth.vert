#version 330 core
// Schattenkarte: nur Tiefe.
#include "skin.glsl"

uniform mat4 uModel;
uniform mat4 uLightViewProj;

void main() {
    vec4 p = vec4(aPos, 1.0);
    vec3 n = aNormal;
    skinVertex(p, n);
    gl_Position = uLightViewProj * uModel * p;
}
