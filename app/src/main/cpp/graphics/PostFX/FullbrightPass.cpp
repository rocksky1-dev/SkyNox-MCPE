#include "graphics/PostFX/PostFxPasses.hpp"
#include "graphics/PostFX/CommonShaders.hpp"
#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

namespace skynox {
namespace {

// Shader-side "night vision" lift used when no version-matched lightmap signature is available.
// It raises shadows and mid-tones and compresses highlights so caves, the Nether and underwater
// scenes stay readable without washing the whole image out.
const char* kFullbrightFragment = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTexture;
uniform float uLift;      // 0.0 .. 1.7 (derived from Strength 1.0x .. 15.0x)

void main() {
    vec3 c = texture(uTexture, vUv).rgb;
    c = c * (1.0 + uLift) + uLift * 0.055;
    // Soft shoulder to avoid hard clipping.
    c = c / (1.0 + c * (uLift * 0.22));
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    // Slight desaturation reduction so lifted darks do not become muddy.
    c = mix(vec3(luma), c, 1.0 + uLift * 0.12);
    FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)GLSL";

} // namespace

bool FullbrightPass::init() {
    program_ = gl::link(shaders::kFullscreenVertex, kFullbrightFragment, "fullbright");
    if (!program_) return false;
    return true;
}

void FullbrightPass::shutdown() {
    gl::destroyProgram(program_);
}

bool FullbrightPass::apply(GLuint srcTex, GLuint dstFbo, int width, int height, float strength) {
    if (!program_ || !dstFbo || width <= 0 || height <= 0) return false;
    float lift = (strength - 1.0f) * 0.12f;
    lift = lift < 0.0f ? 0.0f : (lift > 1.7f ? 1.7f : lift);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(program_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, srcTex);
    gl::setInt(program_, "uTexture", 0);
    gl::setFloat(program_, "uLift", lift);
    glBindFramebuffer(GL_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    gl::drawFullscreenTriangle();
    return glGetError() == GL_NO_ERROR;
}

} // namespace skynox
