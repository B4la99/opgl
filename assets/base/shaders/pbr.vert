#version 330 core
#include "skin.glsl"

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat3 uNormalMat;

out vec3 vWorld;
out vec3 vNormal;
out vec2 vUv;

void main() {
    vec4 p = vec4(aPos, 1.0);
    vec3 n = aNormal;
    skinVertex(p, n);
    vec4 world = uModel * p;
    vWorld = world.xyz;
    vNormal = uNormalMat * n;
    vUv = aUv;
    gl_Position = uViewProj * world;
}
