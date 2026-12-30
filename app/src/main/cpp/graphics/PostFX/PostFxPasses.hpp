#pragma once

#include <GLES3/gl3.h>

namespace skynox {

// Filled by enabled visual modules every frame (GL thread only).
struct PostFxSettings {
    // Fullbright
    bool fullbright = false;
    float fullbrightStrength = 1.0f;

    // Motion blur
    bool motionBlur = false;
    float motionBlurIntensity = 0.5f;
    int motionBlurQuality = 1;       // 0 fast, 1 balanced, 2 smooth
    bool motionBlurAdaptive = true;  // FPS adaptive decay
    bool motionBlurDisableInGui = false;

    // Bloom
    bool bloom = false;
    float bloomThreshold = 0.72f;
    float bloomIntensity = 0.55f;
    float bloomRadius = 1.0f;

    // Color grading
    bool colorGrade = false;
    float saturation = 1.0f;
    float contrast = 1.0f;
    float brightness = 1.0f;
    float vibrance = 0.0f;
    float warmth = 0.0f;
    float tint = 0.0f;

    // Sharpen (CAS-like)
    bool sharpen = false;
    float sharpness = 0.0f;

    // Vignette
    bool vignette = false;
    float vignetteIntensity = 0.35f;
    float vignetteSoftness = 0.5f;
    float vignetteR = 0.06f, vignetteG = 0.04f, vignetteB = 0.10f;

    // Chromatic aberration
    bool chroma = false;
    float chromaStrength = 0.0f;

    // Screen-space controls
    float zoom = 1.0f;    // >= 1.0
    float aspect = 1.0f;  // 1.0 = off

    bool anyActive() const {
        return fullbright || motionBlur || bloom || colorGrade || sharpen || vignette || chroma ||
               zoom > 1.001f || (aspect > 0.001f && aspect < 0.999f) || aspect > 1.001f;
    }
};

// Filled by enabled visual modules every frame (defined in ModuleManager.cpp).
extern PostFxSettings g_postfx;

class MotionBlurPass {
public:
    bool init();
    void shutdown();
    bool ready() const { return program_ != 0; }
    void reset();
    // Renders the blend of sceneTex with the previous accumulated frame. Returns the texture
    // holding the result (owned by this pass) or sceneTex when the pass could not run.
    GLuint apply(GLuint sceneTex, int width, int height, const PostFxSettings& s, float frameMs);
    bool ensureTargets(int width, int height);

private:
    GLuint program_ = 0;
    GLuint fbo_[2] = {0, 0};
    GLuint tex_[2] = {0, 0};
    int width_ = 0, height_ = 0;
    int cur_ = 0;
    bool valid_ = false;
};

class FullbrightPass {
public:
    bool init();
    void shutdown();
    bool ready() const { return program_ != 0; }
    // Renders the lifted image from srcTex into dstFbo (sized width x height).
    bool apply(GLuint srcTex, GLuint dstFbo, int width, int height, float strength);

private:
    GLuint program_ = 0;
};

class BloomPass {
public:
    bool init();
    void shutdown();
    bool ready() const { return brightProgram_ != 0 && blurProgram_ != 0; }
    void reset();
    // Returns the blurred bloom texture, or 0 when the pass is not ready.
    GLuint apply(GLuint srcTex, int width, int height, float threshold, float radius);
    bool ensureTargets(int width, int height);

private:
    GLuint brightProgram_ = 0;
    GLuint blurProgram_ = 0;
    GLuint brightFbo_ = 0, brightTex_ = 0;
    GLuint blurFbo_[2] = {0, 0};
    GLuint blurTex_[2] = {0, 0};
    int width_ = 0, height_ = 0;
};

class ColorGradePass {
public:
    bool init();
    void shutdown();
    bool ready() const { return program_ != 0; }
    // Final composite straight into the currently bound framebuffer (targetFbo).
    void apply(const PostFxSettings& s, GLuint sceneTex, GLuint bloomTex, bool bloomActive,
               int outWidth, int outHeight, GLuint targetFbo);

private:
    GLuint program_ = 0;
};

} // namespace skynox
