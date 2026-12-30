#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uScene;
uniform vec2 uTexel;
uniform float uThreshold;   // 0.0 .. 1.0
uniform float uRadius;      // blur step multiplier, 0.5 .. 2.5
uniform int uMode;          // 0 = bright pass, 1 = separable gaussian blur

// Reference copy of the two bloom passes compiled by BloomPass.cpp (bright pass + 9-tap blur).
void main() {
    if (uMode == 0) {
        vec3 c = texture(uScene, vUv).rgb;
        float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
        float knee = smoothstep(uThreshold, uThreshold + 0.22, luma);
        FragColor = vec4(c * knee, 1.0);
        return;
    }
    const float w[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    // uTexel carries the step direction (x, 0) for horizontal and (0, y) for vertical passes.
    vec3 sum = texture(uScene, vUv).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        vec2 off = uTexel * float(i) * uRadius;
        sum += (texture(uScene, vUv + off).rgb + texture(uScene, vUv - off).rgb) * w[i];
    }
    FragColor = vec4(sum, 1.0);
}
