#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uScene;
uniform float uSaturation;
uniform float uContrast;
uniform float uBrightness;
uniform float uVibrance;
uniform vec3 uTint;

// Reference copy of the colour-grading block compiled by ColorGradePass.cpp. In the live shader
// the same maths runs after sharpening and bloom and before the vignette.
void main() {
    vec3 col = texture(uScene, vUv).rgb;
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, uSaturation);
    float maxC = max(col.r, max(col.g, col.b));
    float minC = min(col.r, min(col.g, col.b));
    col = mix(vec3(luma), col, 1.0 + uVibrance * (1.0 - (maxC - minC)));
    col = (col - 0.5) * uContrast + 0.5;
    col *= uTint;
    col *= uBrightness;
    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
