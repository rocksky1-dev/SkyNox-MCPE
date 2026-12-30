#pragma once

#include "graphics/PostFX/PostFxPasses.hpp"

namespace skynox {

// Owns the GLES3 post-processing chain and renders it on top of the game's finished frame just
// before eglSwapBuffers:
//   default FB -> [Fullbright] -> [Motion Blur] -> [Bloom bright/blur] -> Composite -> default FB
// The Composite pass always runs when any effect is active because it also implements Sharpen,
// Vignette, Chromatic Aberration, Zoom and Aspect stretch in one shader.
class ShaderPipeline {
public:
    static ShaderPipeline& get();

    // GL thread. Safe to call repeatedly; compiles shaders once.
    bool init();
    void shutdown();
    bool ready() const { return initialized_ && !failed_; }
    // Drops FBOs (surface resize / EGL context loss) and retries shader compilation next frame.
    void invalidate();

    // GL thread, default framebuffer. Returns true when post-processing was drawn this frame.
    bool render(const PostFxSettings& s, int fbWidth, int fbHeight, float frameMs);
    bool postFxFailed() const { return failed_; }

private:
    ShaderPipeline() = default;
    bool ensureSceneTargets(int width, int height);
    void releaseSceneTargets();

    FullbrightPass fullbright_;
    MotionBlurPass motionBlur_;
    BloomPass bloom_;
    ColorGradePass composite_;

    GLuint sceneTex_[2] = {0, 0};
    GLuint sceneFbo_[2] = {0, 0};
    GLuint vao_ = 0;
    int width_ = 0, height_ = 0;
    bool initialized_ = false;
    bool failed_ = false;
    int retryCooldown_ = 0;
    GLuint boundVaoBefore_ = 0;
};

} // namespace skynox
