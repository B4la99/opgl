#version 330 core
// Einfarbige Rechtecke fuer das HUD. uRect = (x, y, breite, hoehe) in Bildschirm-Koordinaten (-1..1).
layout(location = 0) in vec3 aPos;
uniform vec4 uRect;
void main() {
    gl_Position = vec4(uRect.xy + aPos.xy * uRect.zw, 0.0, 1.0);
}
