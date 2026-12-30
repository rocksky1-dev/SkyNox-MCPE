#include "graphics/PostFX/PostFxPasses.hpp"
#include "graphics/PostFX/CommonShaders.hpp"
#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

namespace skynox {
namespace {

// Final composite pass: colour grading + CAS-like sharpen + bloom composite + vignette +
// chromatic aberration + digital zoom + aspect stretch, all in a single fullscreen fragment
// shader so enabling any combination costs exactly one extra pass.
const char* kCompositeFragment = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform vec2 uResolution;
uniform float uBloomEnabled;
uniform float uBloomIntensity;
uniform float uZoom;
uniform float uAspect;
uniform float uSaturation;
uniform float uContrast;
uniform float uBrightness;
uniform float uVibrance;
uniform vec3 uTint;
uniform float uSharpen;
uniform float uVignette;
uniform float uVignetteSoft;
uniform vec3 uVignetteColor;
uniform float uChroma;

vec2 mappedUv(vec2 uv) {
    vec2 p = uv - 0.5;
    p.x /= uZoom;
    p.y /= uAspect;
    return p + 0.5;
}

vec3 sceneTap(vec2 uv) {
    return texture(uScene, clamp(uv, vec2(0.001), vec2(0.999))).rgb;
}

void main() {
    vec2 uv0 = mappedUv(vUv);
    if (uv0.x < 0.0 || uv0.x > 1.0 || uv0.y < 0.0 || uv0.y > 1.0) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec2 texel = 1.0 / uResolution;
    vec3 col;
    if (uChroma > 0.0001) {
        vec2 dir = uv0 - 0.5;
        float amt = uChroma * 0.018;
        col.r = sceneTap(uv0 + dir * amt).r;
        col.g = sceneTap(uv0).g;
        col.b = sceneTap(uv0 - dir * amt).b;
    } else {
        col = sceneTap(uv0);
    }

    if (uSharpen > 0.0001) {
        vec3 blur = (sceneTap(uv0 + vec2(texel.x, 0.0)) + sceneTap(uv0 - vec2(texel.x, 0.0))
                   + sceneTap(uv0 + vec2(0.0, texel.y)) + sceneTap(uv0 - vec2(0.0, texel.y))) * 0.25;
        vec3 detail = col - blur;
        // Soft limiter keeps sharpening from ringing on high-contrast pixel-art edges.
        float maxDetail = max(abs(detail.r), max(abs(detail.g), abs(detail.b)));
        float limiter = max(1.0, 3.0 * maxDetail) / max(1.0, 3.0 * maxDetail + 0.001) * 0.6 + 0.4;
        col = clamp(col + detail * (uSharpen * 2.4 * limiter), 0.0, 1.0);
    }

    if (uBloomEnabled > 0.5) {
        col += texture(uBloom, vUv).rgb * uBloomIntensity;
    }

    // Colour grading block.
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, uSaturation);
    float maxC = max(col.r, max(col.g, col.b));
    float minC = min(col.r, min(col.g, col.b));
    float sat = maxC - minC;
    col = mix(vec3(luma), col, 1.0 + uVibrance * (1.0 - sat));
    col = (col - 0.5) * uContrast + 0.5;
    col *= uTint;
    col *= uBrightness;

    // Vignette uses the original screen coordinates so zoom does not weaken it.
    vec2 d = vUv - 0.5;
    float edge = smoothstep(0.28, 0.86 - uVignetteSoft * 0.30, length(d) * (1.0 + uVignette * 0.75));
    col = mix(col, uVignetteColor, clamp(edge * uVignette, 0.0, 0.92));

    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL";

} // namespace

bool ColorGradePass::init() {
    program_ = gl::link(shaders::kFullscreenVertex, kCompositeFragment, "color_grade_composite");
    return program_ != 0;
}

void ColorGradePass::shutdown() {
    gl::destroyProgram(program_);
}

void ColorGradePass::apply(const PostFxSettings& s, GLuint sceneTex, GLuint bloomTex, bool bloomActive,
                           int outWidth, int outHeight, GLuint targetFbo) {
    if (!program_) return;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program_);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTex);
    gl::setInt(program_, "uScene", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomActive && bloomTex ? bloomTex : sceneTex);
    gl::setInt(program_, "uBloom", 1);
    glActiveTexture(GL_TEXTURE0);

    gl::setVec2(program_, "uResolution", static_cast<float>(outWidth), static_cast<float>(outHeight));
    gl::setFloat(program_, "uBloomEnabled", bloomActive && bloomTex ? 1.0f : 0.0f);
    gl::setFloat(program_, "uBloomIntensity", s.bloomIntensity);
    gl::setFloat(program_, "uZoom", s.zoom < 1.0f ? 1.0f : s.zoom);
    gl::setFloat(program_, "uAspect", s.aspect <= 0.0f ? 1.0f : s.aspect);
    gl::setFloat(program_, "uSaturation", s.colorGrade ? s.saturation : 1.0f);
    gl::setFloat(program_, "uContrast", s.colorGrade ? s.contrast : 1.0f);
    gl::setFloat(program_, "uBrightness", s.colorGrade ? s.brightness : 1.0f);
    gl::setFloat(program_, "uVibrance", s.colorGrade ? s.vibrance : 0.0f);
    if (s.colorGrade) {
        float r = 1.0f + s.warmth * 0.14f + s.tint * 0.04f;
        float g = 1.0f - s.tint * 0.10f;
        float b = 1.0f - s.warmth * 0.14f - s.tint * 0.04f;
        gl::setVec3(program_, "uTint", r, g, b);
    } else {
        gl::setVec3(program_, "uTint", 1.0f, 1.0f, 1.0f);
    }
    gl::setFloat(program_, "uSharpen", s.sharpen ? s.sharpness : 0.0f);
    gl::setFloat(program_, "uVignette", s.vignette ? s.vignetteIntensity : 0.0f);
    gl::setFloat(program_, "uVignetteSoft", s.vignetteSoftness);
    gl::setVec3(program_, "uVignetteColor", s.vignetteR, s.vignetteG, s.vignetteB);
    gl::setFloat(program_, "uChroma", s.chroma ? s.chromaStrength : 0.0f);

    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(0, 0, outWidth, outHeight);
    gl::drawFullscreenTriangle();
}

} // namespace skynox
