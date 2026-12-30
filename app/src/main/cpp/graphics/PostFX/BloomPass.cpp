#include "graphics/PostFX/PostFxPasses.hpp"
#include "graphics/PostFX/CommonShaders.hpp"
#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

#include <algorithm>

namespace skynox {
namespace {

const char* kBloomBrightFragment = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTexture;
uniform float uThreshold;

vec3 tap(vec2 uv) { return texture(uTexture, uv).rgb; }

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uTexture, 0));
    // 4-tap box downsample for a stable, alias-free bright pass.
    vec3 c = (tap(vUv + texel * vec2(-0.5, -0.5)) + tap(vUv + texel * vec2(0.5, -0.5))
            + tap(vUv + texel * vec2(-0.5, 0.5)) + tap(vUv + texel * vec2(0.5, 0.5))) * 0.25;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    // Soft knee so bright surfaces bloom gradually instead of popping.
    float knee = 0.12;
    float soft = clamp(luma - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 0.0001);
    float contribution = max(soft, luma - uThreshold) / max(luma, 0.0001);
    FragColor = vec4(c * max(contribution, 0.0), 1.0);
}
)GLSL";

const char* kBloomBlurFragment = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTexture;
uniform vec2 uDirection;   // texel-space step * radius
uniform float uRadius;

void main() {
    // 9-tap gaussian kernel (sigma ~ 2.1) with linear-sampling offsets.
    const float w0 = 0.2270270270;
    const float w1 = 0.3162162162;
    const float w2 = 0.0702702703;
    vec3 c = texture(uTexture, vUv).rgb * w0;
    c += texture(uTexture, vUv + uDirection * 1.3846153846 * uRadius).rgb * w1;
    c += texture(uTexture, vUv - uDirection * 1.3846153846 * uRadius).rgb * w1;
    c += texture(uTexture, vUv + uDirection * 3.2307692308 * uRadius).rgb * w2;
    c += texture(uTexture, vUv - uDirection * 3.2307692308 * uRadius).rgb * w2;
    FragColor = vec4(c, 1.0);
}
)GLSL";

} // namespace

bool BloomPass::init() {
    brightProgram_ = gl::link(shaders::kFullscreenVertex, kBloomBrightFragment, "bloom_bright");
    blurProgram_ = gl::link(shaders::kFullscreenVertex, kBloomBlurFragment, "bloom_blur");
    if (!brightProgram_ || !blurProgram_) {
        shutdown();
        return false;
    }
    return true;
}

void BloomPass::shutdown() {
    gl::destroyProgram(brightProgram_);
    gl::destroyProgram(blurProgram_);
    gl::destroyFbo(brightFbo_);
    gl::destroyTexture(brightTex_);
    for (int i = 0; i < 2; ++i) {
        gl::destroyFbo(blurFbo_[i]);
        gl::destroyTexture(blurTex_[i]);
    }
    width_ = height_ = 0;
}

void BloomPass::reset() {
    width_ = height_ = 0;
    gl::destroyFbo(brightFbo_);
    gl::destroyTexture(brightTex_);
    for (int i = 0; i < 2; ++i) {
        gl::destroyFbo(blurFbo_[i]);
        gl::destroyTexture(blurTex_[i]);
    }
}

bool BloomPass::ensureTargets(int width, int height) {
    int w = std::max(2, width / 2);
    int h = std::max(2, height / 2);
    if (w == width_ && h == height_ && brightFbo_ && blurFbo_[0] && blurFbo_[1]) return true;
    reset();
    brightTex_ = gl::createTexture(w, h);
    if (!brightTex_) return false;
    brightFbo_ = gl::createFbo(brightTex_, w, h);
    if (!brightFbo_) return false;
    for (int i = 0; i < 2; ++i) {
        blurTex_[i] = gl::createTexture(w, h);
        if (!blurTex_[i]) return false;
        blurFbo_[i] = gl::createFbo(blurTex_[i], w, h);
        if (!blurFbo_[i]) return false;
    }
    width_ = w;
    height_ = h;
    return true;
}

GLuint BloomPass::apply(GLuint srcTex, int width, int height, float threshold, float radius) {
    if (!ready() || width <= 0 || height <= 0) return 0;
    if (!ensureTargets(width, height)) return 0;
    const int w = width_, h = height_;
    threshold = std::clamp(threshold, 0.0f, 1.5f);
    radius = std::clamp(radius, 0.25f, 3.0f);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glActiveTexture(GL_TEXTURE0);

    // Bright pass -> brightFbo_
    glUseProgram(brightProgram_);
    glBindTexture(GL_TEXTURE_2D, srcTex);
    gl::setInt(brightProgram_, "uTexture", 0);
    gl::setFloat(brightProgram_, "uThreshold", threshold);
    glBindFramebuffer(GL_FRAMEBUFFER, brightFbo_);
    glViewport(0, 0, w, h);
    gl::drawFullscreenTriangle();

    // Two separable blur iterations (H -> V) ping-ponging between blurFbo_[0] and blurFbo_[1].
    glUseProgram(blurProgram_);
    gl::setInt(blurProgram_, "uTexture", 0);
    int src = 0;
    GLuint input = brightTex_;
    for (int iter = 0; iter < 2; ++iter) {
        // Horizontal: input -> blurFbo_[src]
        glBindTexture(GL_TEXTURE_2D, input);
        gl::setVec2(blurProgram_, "uDirection", 1.0f / w, 0.0f);
        gl::setFloat(blurProgram_, "uRadius", radius);
        glBindFramebuffer(GL_FRAMEBUFFER, blurFbo_[src]);
        glViewport(0, 0, w, h);
        gl::drawFullscreenTriangle();
        input = blurTex_[src];
        // Vertical: input -> blurFbo_[1 - src]
        int dst = 1 - src;
        glBindTexture(GL_TEXTURE_2D, input);
        gl::setVec2(blurProgram_, "uDirection", 0.0f, 1.0f / h);
        gl::setFloat(blurProgram_, "uRadius", radius);
        glBindFramebuffer(GL_FRAMEBUFFER, blurFbo_[dst]);
        glViewport(0, 0, w, h);
        gl::drawFullscreenTriangle();
        src = dst;
        input = blurTex_[src];
    }
    return blurTex_[src];
}

} // namespace skynox
