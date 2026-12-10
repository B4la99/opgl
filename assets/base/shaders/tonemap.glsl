// Gemeinsame Hilfen: Farbe von linear zu Bildschirm. Per #include "tonemap.glsl" einbinden.
vec3 acesFilm(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// tonemap: 0 nur Gamma, 1 ACES + Gamma, 2 unveraendert linear (HDR-Zwischenbild, Nachbearbeitung macht den Rest)
vec3 linearToScreen(vec3 c, float exposure, int tonemap) {
    if (tonemap == 2) return c;
    c *= exposure;
    if (tonemap != 0) c = acesFilm(c);
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}
