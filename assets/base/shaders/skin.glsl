// Gemeinsame Vertex-Eingaben und Skelett-Animation. Per #include "skin.glsl" einbinden.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aJoints;
layout(location = 4) in vec4 aWeights;

uniform int uSkinned;
uniform mat4 uJoints[64];

void skinVertex(inout vec4 p, inout vec3 n) {
    if (uSkinned != 0) {
        mat4 s = aWeights.x * uJoints[int(aJoints.x)] + aWeights.y * uJoints[int(aJoints.y)] +
                 aWeights.z * uJoints[int(aJoints.z)] + aWeights.w * uJoints[int(aJoints.w)];
        p = s * p;
        n = mat3(s) * n;
    }
}
