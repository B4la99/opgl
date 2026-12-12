#version 330 core
// Schattenkarte: nur Tiefe.
#include "skin.glsl"

#ifdef INSTANCED
layout(location = 5) in mat4 aInstance;
#define MODEL_M aInstance
#else
uniform mat4 uModel;
#define MODEL_M uModel
#endif
uniform mat4 uLightViewProj;

void main() {
    vec4 p = vec4(aPos, 1.0);
    vec3 n = aNormal;
    skinVertex(p, n);
    gl_Position = uLightViewProj * MODEL_M * p;
}
