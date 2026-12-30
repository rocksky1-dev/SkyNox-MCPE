#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uScene;
uniform vec2 uTexel;
uniform float uSharpness;   // 0.0 .. 1.0

// Contrast adaptive sharpening (CAS-like) with a soft limiter for bright edges.
// The live renderer folds this stage into the composite pass of ColorGradePass.cpp.
void main() {
    vec3 c = texture(uScene, vUv).rgb;
    vec3 blur = (texture(uScene, vUv + vec2(uTexel.x, 0.0)).rgb
               + texture(uScene, vUv - vec2(uTexel.x, 0.0)).rgb
               + texture(uScene, vUv + vec2(0.0, uTexel.y)).rgb
               + texture(uScene, vUv - vec2(0.0, uTexel.y)).rgb) * 0.25;
    vec3 detail = c - blur;
    float maxDetail = max(abs(detail.r), max(abs(detail.g), abs(detail.b)));
    float limiter = max(1.0, 3.0 * maxDetail) / max(1.0, 3.0 * maxDetail + 0.001) * 0.6 + 0.4;
    FragColor = vec4(clamp(c + detail * (uSharpness * 2.4 * limiter), 0.0, 1.0), 1.0);
}
