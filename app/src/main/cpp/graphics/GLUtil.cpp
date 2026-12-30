#include "graphics/GLUtil.hpp"
#include "core/Logger.hpp"

#include <vector>

namespace skynox::gl {

GLuint compile(GLenum type, const char* source, const char* tag) {
    GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? static_cast<size_t>(len) : 1, '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        SX_LOGE("GL: shader '%s' compile failed: %s", tag, log.data());
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint link(const char* vertexSrc, const char* fragmentSrc, const char* tag) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertexSrc, tag);
    if (!vs) return 0;
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSrc, tag);
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len > 1 ? static_cast<size_t>(len) : 1, '\0');
        glGetProgramInfoLog(program, len, nullptr, log.data());
        SX_LOGE("GL: program '%s' link failed: %s", tag, log.data());
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

void destroyProgram(GLuint& program) {
    if (program) {
        glDeleteProgram(program);
        program = 0;
    }
}

GLuint createTexture(int width, int height, GLint internalFormat, GLenum format) {
    if (width <= 0 || height <= 0) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#if defined(GL_UNPACK_ALIGNMENT_1)
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
#endif
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, GL_UNSIGNED_BYTE, nullptr);
    GLint err = glGetError();
    if (err != GL_NO_ERROR) {
        SX_LOGE("GL: createTexture %dx%d failed err=0x%x", width, height, err);
        glDeleteTextures(1, &tex);
        return 0;
    }
    return tex;
}

GLuint createFbo(GLuint colorTex, int width, int height) {
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        SX_LOGE("GL: framebuffer incomplete 0x%x (%dx%d)", status, width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo);
        return 0;
    }
    (void)width;
    (void)height;
    return fbo;
}

void destroyTexture(GLuint& tex) {
    if (tex) {
        glDeleteTextures(1, &tex);
        tex = 0;
    }
}

void destroyFbo(GLuint& fbo) {
    if (fbo) {
        glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }
}

GLint uniform(GLuint program, const char* name) {
    return glGetUniformLocation(program, name);
}

void setInt(GLuint program, const char* name, int v) {
    GLint loc = glGetUniformLocation(program, name);
    if (loc >= 0) glUniform1i(loc, v);
}

void setFloat(GLuint program, const char* name, float v) {
    GLint loc = glGetUniformLocation(program, name);
    if (loc >= 0) glUniform1f(loc, v);
}

void setVec2(GLuint program, const char* name, float x, float y) {
    GLint loc = glGetUniformLocation(program, name);
    if (loc >= 0) glUniform2f(loc, x, y);
}

void setVec3(GLuint program, const char* name, float x, float y, float z) {
    GLint loc = glGetUniformLocation(program, name);
    if (loc >= 0) glUniform3f(loc, x, y, z);
}

void drawFullscreenTriangle() {
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

GlStateGuard::GlStateGuard() {
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_BLEND, &blend);
    glGetIntegerv(GL_DEPTH_TEST, &depthTest);
    glGetIntegerv(GL_SCISSOR_TEST, &scissorTest);
    glGetIntegerv(GL_CULL_FACE, &cullFace);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrc);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDst);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    valid = true;
}

GlStateGuard::~GlStateGuard() {
    if (!valid) return;
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(fbo));
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glUseProgram(static_cast<GLuint>(program));
    glActiveTexture(static_cast<GLenum>(activeTexture));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(tex2d));
    glBindVertexArray(static_cast<GLuint>(vao));
    if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (scissorTest) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    if (cullFace) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    glBlendFunc(static_cast<GLenum>(blendSrc), static_cast<GLenum>(blendDst));
    glDepthMask(depthMask);
    glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
}

} // namespace skynox::gl
