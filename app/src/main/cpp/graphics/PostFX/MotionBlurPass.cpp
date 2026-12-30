#include "graphics/PostFX/PostFxPasses.hpp"
#include "graphics/PostFX/CommonShaders.hpp"
#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

#include <algorithm>

namespace skynox {
namespace {

// Multi-tap variant: quality selects how many previous-frame taps are blended. The accumulation
// buffer makes even the 2-tap path temporally smooth (exponential moving average of frames).
const char* kMotionBlurFragment = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uCurrentFrame;
uniform sampler2D uPreviousFrame;
uniform float uIntensity;   // 0.0 (off) to 1.0 (strong smooth blur)
uniform float uDecay;       // FPS-adaptive blend factor
uniform vec2 uTexel;
uniform int uQuality;       // 0 fast, 1 balanced, 2 smooth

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
)GLSL";

} // namespace

bool MotionBlurPass::init() {
    program_ = gl::link(shaders::kFullscreenVertex, kMotionBlurFragment, "motion_blur");
    if (!program_) return false;
    valid_ = false;
    return true;
}

void MotionBlurPass::shutdown() {
    gl::destroyProgram(program_);
    for (int i = 0; i < 2; ++i) {
        gl::destroyFbo(fbo_[i]);
        gl::destroyTexture(tex_[i]);
    }
    width_ = height_ = 0;
    valid_ = false;
}

void MotionBlurPass::reset() {
    valid_ = false;
}

bool MotionBlurPass::ensureTargets(int width, int height) {
    if (width == width_ && height == height_ && fbo_[0] && fbo_[1]) return true;
    for (int i = 0; i < 2; ++i) {
        gl::destroyFbo(fbo_[i]);
        gl::destroyTexture(tex_[i]);
        tex_[i] = gl::createTexture(width, height);
        if (!tex_[i]) return false;
        fbo_[i] = gl::createFbo(tex_[i], width, height);
        if (!fbo_[i]) return false;
    }
    width_ = width;
    height_ = height;
    valid_ = false;
    return true;
}

GLuint MotionBlurPass::apply(GLuint sceneTex, int width, int height, const PostFxSettings& s, float frameMs) {
    if (!program_ || !s.motionBlur || s.motionBlurIntensity <= 0.001f) {
        valid_ = false;
        return sceneTex;
    }
    if (!ensureTargets(width, height)) return sceneTex;
    if (!valid_) {
        // First frame after enable/resize: seed both accumulation textures with the current scene
        // so there is no flash of black or stale content.
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(program_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneTex);
        gl::setInt(program_, "uCurrentFrame", 0);
        gl::setInt(program_, "uPreviousFrame", 0);
        gl::setFloat(program_, "uIntensity", 1.0f);
        gl::setFloat(program_, "uDecay", 1.0f);
        gl::setVec2(program_, "uTexel", 1.0f / width, 1.0f / height);
        gl::setInt(program_, "uQuality", 0);
        glViewport(0, 0, width, height);
        for (int i = 0; i < 2; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_[i]);
            gl::drawFullscreenTriangle();
        }
        cur_ = 0;
        valid_ = true;
        return tex_[cur_];
    }
    int next = 1 - cur_;
    float decay = 1.0f;
    if (s.motionBlurAdaptive) {
        // At low FPS each frame covers more time, so blend less to keep the trail length constant.
        decay = std::clamp(frameMs / 16.667f, 0.25f, 1.0f);
    }
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, tex_[cur_]);
    gl::setInt(program_, "uCurrentFrame", 0);
    gl::setInt(program_, "uPreviousFrame", 1);
    gl::setFloat(program_, "uIntensity", s.motionBlurIntensity);
    gl::setFloat(program_, "uDecay", decay);
    gl::setVec2(program_, "uTexel", 1.0f / width, 1.0f / height);
    gl::setInt(program_, "uQuality", s.motionBlurQuality);
    glViewport(0, 0, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_[next]);
    gl::drawFullscreenTriangle();
    glActiveTexture(GL_TEXTURE0);
    cur_ = next;
    return tex_[cur_];
}

} // namespace skynox
