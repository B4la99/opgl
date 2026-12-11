#version 330 core
// Pixel-Look: grobe Pixel, wenige Farbstufen, geordnetes Dithering.
// renderer.post.passes = {"post_pixel"};  params: u_size (Pixelblock, 0 = 4), u_levels (Stufen pro Kanal, 0 = 8),
// u_dither (0..1, Standard 0 = aus), u_outline (0..1 Kantenlinien, Standard 0 = aus). Ungesetzte Parameter sind 0.
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2 uTexel;
uniform float u_size;
uniform float u_levels;
uniform float u_dither;
uniform float u_outline;

float bayer4(ivec2 p) {
    int x = p.x & 3, y = p.y & 3;
    int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(m[y * 4 + x]) + 0.5) / 16.0;
}

void main() {
    float block = u_size > 0.0 ? max(u_size, 1.0) : 4.0;
    vec2 px = vUv / uTexel;                         // Pixelkoordinate
    vec2 cell = floor(px / block);
    vec2 uv = (cell + 0.5) * block * uTexel;
    vec3 c = texture(uTex, uv).rgb;
    if (u_outline > 0.0) {                          // Kante, wenn ein Nachbarblock deutlich anders ist
        vec2 d = block * uTexel;
        float l = dot(c, vec3(0.299, 0.587, 0.114));
        float e = 0.0;
        e = max(e, abs(l - dot(texture(uTex, uv + vec2(d.x, 0)).rgb, vec3(0.299, 0.587, 0.114))));
        e = max(e, abs(l - dot(texture(uTex, uv + vec2(0, d.y)).rgb, vec3(0.299, 0.587, 0.114))));
        c *= 1.0 - u_outline * smoothstep(0.08, 0.25, e);
    }
    float levels = u_levels > 0.0 ? max(u_levels, 2.0) : 8.0;
    float t = (bayer4(ivec2(cell)) - 0.5) * u_dither / levels;
    c = floor(clamp(c + t, 0.0, 1.0) * (levels - 1.0) + 0.5) / (levels - 1.0);
    fragColor = vec4(c, 1.0);
}
