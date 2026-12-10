#version 330 core
// Beispiel fuer einen eigenen Post-Pass: renderer.post.passes = {"post_grayscale"}; params: u_amount
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uTex;
uniform float u_amount;
void main() {
    vec3 c = texture(uTex, vUv).rgb;
    float g = dot(c, vec3(0.299, 0.587, 0.114));
    fragColor = vec4(mix(c, vec3(g), u_amount), 1.0);
}
