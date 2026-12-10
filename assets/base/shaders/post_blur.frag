#version 330 core
// Gauss-Weichzeichner in einer Richtung (9 Taps, nutzt lineare Filterung).
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uDir;   // (1/Breite, 0) oder (0, 1/Hoehe)
void main() {
    const float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 c = texture(uTex, vUv).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        c += texture(uTex, vUv + uDir * float(i)).rgb * w[i];
        c += texture(uTex, vUv - uDir * float(i)).rgb * w[i];
    }
    FragColor = vec4(c, 1.0);
}
