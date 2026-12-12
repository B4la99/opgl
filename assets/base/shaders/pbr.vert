#version 330 core
#include "skin.glsl"

// INSTANCED: der Renderer zeichnet gleiche Objekte in einem Aufruf; die Modellmatrix kommt dann pro Instanz als Attribut 5..8.
#ifdef INSTANCED
layout(location = 5) in mat4 aInstance;
#define MODEL_M aInstance
#define NORMAL_M transpose(inverse(mat3(aInstance)))
#else
uniform mat4 uModel;
uniform mat3 uNormalMat;
#define MODEL_M uModel
#define NORMAL_M uNormalMat
#endif
uniform mat4 uViewProj;

out vec3 vWorld;
out vec3 vNormal;
out vec2 vUv;

void main() {
    vec4 p = vec4(aPos, 1.0);
    vec3 n = aNormal;
    skinVertex(p, n);
    vec4 world = MODEL_M * p;
    vWorld = world.xyz;
    vNormal = NORMAL_M * n;
    vUv = aUv;
    gl_Position = uViewProj * world;
}
