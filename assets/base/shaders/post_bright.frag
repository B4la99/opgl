#version 330 core
// Helle Bildteile herausfiltern (fuer Bloom), beim Verkleinern.
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTex;
uniform float uThreshold;
void main() {
    vec3 c = texture(uTex, vUv).rgb;
    if (any(isnan(c)) || any(isinf(c))) c = vec3(0.0);  // ein kaputtes Pixel darf nicht den ganzen Schein vergiften
    c = min(c, vec3(64.0));
    float l = max(c.r, max(c.g, c.b));
    FragColor = vec4(c * smoothstep(uThreshold * 0.5, uThreshold * 1.5, l), 1.0);
}
