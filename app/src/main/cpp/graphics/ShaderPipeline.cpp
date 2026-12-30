#include "graphics/ShaderPipeline.hpp"
#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

#include <algorithm>

namespace skynox {
namespace {
void clearGlErrors() {
    for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
}
} // namespace

ShaderPipeline& ShaderPipeline::get() {
    static ShaderPipeline instance;
    return instance;
}

bool ShaderPipeline::init() {
    if (initialized_ && !failed_) return true;
    if (initialized_ && failed_) {
        // Previous attempt failed: release anything partially created and retry.
        shutdown();
    }
    clearGlErrors();
    bool ok = fullbright_.init();
    ok = motionBlur_.init() && ok;
    ok = bloom_.init() && ok;
    ok = composite_.init() && ok;
    if (!ok) {
        SX_LOGE("ShaderPipeline: one or more shaders failed to compile; post-processing disabled");
        shutdown();
        failed_ = true;
        retryCooldown_ = 300;
        return false;
    }
    glGenVertexArrays(1, &vao_);
    initialized_ = true;
    failed_ = false;
    SX_LOGI("ShaderPipeline: GLES3 post-processing programs compiled");
    return true;
}

void ShaderPipeline::shutdown() {
    fullbright_.shutdown();
    motionBlur_.shutdown();
    bloom_.shutdown();
    composite_.shutdown();
    releaseSceneTargets();
    if (vao_) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    initialized_ = false;
}

void ShaderPipeline::invalidate() {
    releaseSceneTargets();
    width_ = height_ = 0;
    if (initialized_) {
        // Shader programs live in the EGL context; on context loss they are gone. Recompile on
        // the next frame instead of assuming the old program ids are valid.
        shutdown();
    }
    failed_ = false;
    retryCooldown_ = 0;
}

void ShaderPipeline::releaseSceneTargets() {
    for (int i = 0; i < 2; ++i) {
        gl::destroyFbo(sceneFbo_[i]);
        gl::destroyTexture(sceneTex_[i]);
    }
    width_ = height_ = 0;
}

bool ShaderPipeline::ensureSceneTargets(int width, int height) {
    if (width == width_ && height == height_ && sceneFbo_[0] && sceneFbo_[1] && sceneTex_[0] && sceneTex_[1]) return true;
    releaseSceneTargets();
    for (int i = 0; i < 2; ++i) {
        sceneTex_[i] = gl::createTexture(width, height);
        if (!sceneTex_[i]) {
            releaseSceneTargets();
            return false;
        }
        sceneFbo_[i] = gl::createFbo(sceneTex_[i], width, height);
        if (!sceneFbo_[i]) {
            releaseSceneTargets();
            return false;
        }
    }
    width_ = width;
    height_ = height;
    return true;
}

bool ShaderPipeline::render(const PostFxSettings& s, int fbWidth, int fbHeight, float frameMs) {
    if (fbWidth <= 0 || fbHeight <= 0) return false;
    if (!s.anyActive()) {
        motionBlur_.reset();
        return false;
    }
    if (failed_) {
        if (--retryCooldown_ > 0) return false;
        failed_ = false;
        initialized_ = false;
    }
    if (!initialized_ && !init()) return false;
    if (!ensureSceneTargets(fbWidth, fbHeight)) return false;

    gl::GlStateGuard guard;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, reinterpret_cast<GLint*>(&boundVaoBefore_));
    glBindVertexArray(vao_);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    clearGlErrors();

    // 1. Grab the finished game frame from the default framebuffer.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTex_[0]);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, fbWidth, fbHeight);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        SX_LOGE("ShaderPipeline: glCopyTexSubImage2D failed (0x%04x); disabling post-FX for a while", err);
        failed_ = true;
        retryCooldown_ = 600;
        return false;
    }

    int srcIndex = 0;
    // 2. Fullbright lift.
    if (s.fullbright && fullbright_.ready()) {
        int dstIndex = 1 - srcIndex;
        if (fullbright_.apply(sceneTex_[srcIndex], sceneFbo_[dstIndex], fbWidth, fbHeight, s.fullbrightStrength)) {
            srcIndex = dstIndex;
        }
    }
    GLuint srcTex = sceneTex_[srcIndex];

    // 3. Motion blur temporal accumulation.
    if (s.motionBlur && motionBlur_.ready()) {
        GLuint blurred = motionBlur_.apply(srcTex, fbWidth, fbHeight, s, frameMs);
        if (blurred) srcTex = blurred;
    }

    // 4. Bloom bright pass + separable blur (half resolution).
    GLuint bloomTex = 0;
    if (s.bloom && bloom_.ready()) {
        bloomTex = bloom_.apply(srcTex, fbWidth, fbHeight, s.bloomThreshold, s.bloomRadius);
    }

    // 5. Final composite straight to the default framebuffer.
    composite_.apply(s, srcTex, bloomTex, bloomTex != 0, fbWidth, fbHeight, 0);
    err = glGetError();
    glBindVertexArray(boundVaoBefore_);
    if (err != GL_NO_ERROR) {
        SX_LOGE("ShaderPipeline: post-processing GL error 0x%04x; disabling post-FX for a while", err);
        failed_ = true;
        retryCooldown_ = 600;
        return false;
    }
    return true;
}

} // namespace skynox
