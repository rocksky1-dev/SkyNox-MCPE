#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uCurrentFrame;
uniform sampler2D uPreviousFrame;
uniform float uIntensity;   // 0.0 (off) to 1.0 (strong smooth blur)
uniform float uDecay;       // FPS-adaptive blend factor
uniform vec2 uTexel;
uniform int uQuality;       // 0 fast, 1 balanced, 2 smooth

// Reference copy of the fragment shader compiled by MotionBlurPass.cpp. The engine embeds the
// GLSL inline so no runtime asset I/O is needed inside the game process; keep both in sync.
void main() {
    float blend = clamp(uIntensity * uDecay, 0.0, 0.92);
    vec3 curr = texture(uCurrentFrame, vUv).rgb;
    vec3 prev;
    if (uQuality == 0) {
        prev = texture(uPreviousFrame, vUv).rgb;
    } else if (uQuality == 1) {
        prev = (texture(uPreviousFrame, vUv).rgb
              + texture(uPreviousFrame, vUv + vec2(uTexel.x, 0.0)).rgb
              + texture(uPreviousFrame, vUv - vec2(uTexel.x, 0.0)).rgb
              + texture(uPreviousFrame, vUv + vec2(0.0, uTexel.y)).rgb) * 0.25;
    } else {
        prev = texture(uPreviousFrame, vUv).rgb * 0.4;
        prev += texture(uPreviousFrame, vUv + vec2(uTexel.x, uTexel.y) * 1.5).rgb * 0.15;
        prev += texture(uPreviousFrame, vUv - vec2(uTexel.x, uTexel.y) * 1.5).rgb * 0.15;
        prev += texture(uPreviousFrame, vUv + vec2(uTexel.x, -uTexel.y) * 1.5).rgb * 0.15;
        prev += texture(uPreviousFrame, vUv + vec2(-uTexel.x, uTexel.y) * 1.5).rgb * 0.15;
    }
    FragColor = vec4(mix(curr, prev, blend), 1.0);
}
