#version 330 core
// Metallic/Roughness-PBR (Cook-Torrance), bis zu 8 Lichter, Schatten fuer ein Directional-Licht,
// Himmelslicht als Umgebung, Nebel, Tonemapping. Eingabe in linearem Farbraum.
#include "tonemap.glsl"

in vec3 vWorld;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;

// Material
uniform sampler2D u_albedo;
uniform sampler2D u_normal;
uniform sampler2D u_orm;       // G = Roughness, B = Metallic (glTF)
uniform sampler2D u_emissive;
uniform int uHasAlbedo, uHasNormal, uHasOrm, uHasEmissive;
uniform vec4 uColor;
uniform float uMetallic, uRoughness, uNormalScale;
uniform vec3 uEmissive;
uniform int uTriplanar;
uniform float uUvScale;

// Szene
uniform vec3 uCamPos;
uniform float uExposure;
uniform int uTonemap;
uniform float uAmbient;
uniform vec3 uSkyTop, uSkyHorizon, uSkyGround;
uniform samplerCube uSkyCube;
uniform int uHasSkyCube;
uniform vec3 uFogColor;
uniform float uFogDensity;

const int MAX_LIGHTS = 8;
uniform int uNumLights;
uniform int uLightType[MAX_LIGHTS];   // 0 Directional, 1 Point, 2 Spot
uniform vec3 uLightColor[MAX_LIGHTS];
uniform vec3 uLightPos[MAX_LIGHTS];
uniform vec3 uLightDir[MAX_LIGHTS];
uniform float uLightRange[MAX_LIGHTS];
uniform vec4 uLightCone[MAX_LIGHTS];  // x = cos(innen), y = cos(aussen)

uniform sampler2D uShadowMap;
uniform int uShadowOn;
uniform int uShadowLight;
uniform mat4 uLightViewProj;
uniform float uShadowTexel;
uniform float uShadowBias;

const float PI = 3.14159265;

float shadowFactor(vec3 world, vec3 n, vec3 l) {
    vec4 lp = uLightViewProj * vec4(world + n * 0.04, 1.0);
    vec3 p = lp.xyz / lp.w * 0.5 + 0.5;
    if (p.z > 1.0) return 1.0;
    float bias = uShadowBias * (1.0 - clamp(dot(n, l), 0.0, 1.0)) + uShadowBias * 0.5;
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y) {
            float d = texture(uShadowMap, p.xy + vec2(x, y) * uShadowTexel).r;
            lit += (p.z - bias) <= d ? 1.0 : 0.0;
        }
    return lit / 9.0;
}

vec3 perturbNormal(vec3 N, vec3 p, vec2 uv, vec3 tn) {
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)));
    return normalize(mat3(T * invmax, B * invmax, N) * tn);
}

float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float geometrySmith(float NdotV, float NdotL, float a) {
    float k = (a + 1.0) * (a + 1.0) / 8.0;
    return (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
}
vec3 fresnel(float c, vec3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - c, 5.0);
}

vec3 ambientDiffuse(vec3 n) {
    if (uHasSkyCube != 0) return textureLod(uSkyCube, n, 7.0).rgb;
    float t = n.y * 0.5 + 0.5;
    return n.y > 0.0 ? mix(uSkyHorizon, uSkyTop, n.y) : mix(uSkyHorizon, uSkyGround, -n.y);
}
vec3 ambientSpecular(vec3 r, float rough) {
    if (uHasSkyCube != 0) return textureLod(uSkyCube, r, rough * 7.0).rgb;
    vec3 sky = r.y > 0.0 ? mix(uSkyHorizon, uSkyTop, r.y) : mix(uSkyHorizon, uSkyGround, -r.y);
    return mix(sky, ambientDiffuse(r), rough);
}

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec2 uv = vUv;
    if (uTriplanar != 0) {
        vec3 a = abs(N);
        if (a.y >= a.x && a.y >= a.z) uv = vWorld.xz;
        else if (a.x >= a.z)          uv = vWorld.zy;
        else                          uv = vWorld.xy;
        uv *= uUvScale;
    }

    vec4 base = texture(u_albedo, uv) * uColor;
    float metallic = uMetallic, rough = uRoughness;
    if (uHasOrm != 0) {
        vec3 orm = texture(u_orm, uv).rgb;
        rough *= orm.g;
        metallic *= orm.b;
    }
    rough = clamp(rough, 0.04, 1.0);
    if (uHasNormal != 0) {
        vec3 tn = texture(u_normal, uv).xyz * 2.0 - 1.0;
        tn.xy *= uNormalScale;
        N = perturbNormal(N, vWorld, uv, normalize(tn));
    }
    vec3 emissive = uEmissive;
    if (uHasEmissive != 0) emissive *= texture(u_emissive, uv).rgb;
    else if (uEmissive == vec3(0.0)) emissive = vec3(0.0);

    vec3 V = normalize(uCamPos - vWorld);
    float NdotV = max(dot(N, V), 1e-3);
    vec3 f0 = mix(vec3(0.04), base.rgb, metallic);
    vec3 diffuseColor = base.rgb * (1.0 - metallic);
    float a = rough * rough;

    vec3 color = vec3(0.0);
    for (int i = 0; i < uNumLights; ++i) {
        vec3 L;
        float atten = 1.0;
        if (uLightType[i] == 0) {
            L = -uLightDir[i];
        } else {
            vec3 d = uLightPos[i] - vWorld;
            float dist = length(d);
            L = d / max(dist, 1e-4);
            float r = clamp(1.0 - pow(dist / uLightRange[i], 4.0), 0.0, 1.0);
            atten = r * r / (dist * dist + 1.0);
            if (uLightType[i] == 2) {
                float cd = dot(-L, uLightDir[i]);
                atten *= clamp((cd - uLightCone[i].y) / max(uLightCone[i].x - uLightCone[i].y, 1e-4), 0.0, 1.0);
            }
        }
        float NdotL = max(dot(N, L), 0.0);
        if (NdotL <= 0.0 || atten <= 0.0) continue;

        float shadow = 1.0;
        if (uShadowOn != 0 && i == uShadowLight) shadow = shadowFactor(vWorld, normalize(vNormal), L);

        vec3 H = normalize(V + L);
        float NdotH = max(dot(N, H), 0.0);
        float VdotH = max(dot(V, H), 0.0);
        vec3 F = fresnel(VdotH, f0);
        float D = distributionGGX(NdotH, a);
        float G = geometrySmith(NdotV, NdotL, a);
        vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-3);
        vec3 kd = (1.0 - F);
        color += (kd * diffuseColor / PI + specular) * uLightColor[i] * NdotL * atten * shadow;
    }

    // Umgebung aus dem Himmel
    vec3 F = fresnel(NdotV, f0) ;
    vec3 kd = 1.0 - F;
    color += uAmbient * (kd * diffuseColor * ambientDiffuse(N) + ambientSpecular(reflect(-V, N), rough) * mix(F, f0, 0.5) * (1.0 - 0.6 * rough));
    color += emissive;

    float fog = 1.0 - exp(-uFogDensity * length(vWorld - uCamPos));
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));
    FragColor = vec4(linearToScreen(color, uExposure, uTonemap), base.a);
}
