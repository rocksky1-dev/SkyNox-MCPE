#pragma once

#include <GLES3/gl3.h>
#include <string>

namespace skynox::gl {

// Compiles a shader and logs the driver log with the given tag on failure (returns 0).
GLuint compile(GLenum type, const char* source, const char* tag);
// Links a vertex + fragment pair. Deletes shaders afterwards. Returns 0 on failure.
GLuint link(const char* vertexSrc, const char* fragmentSrc, const char* tag);
void destroyProgram(GLuint& program);

// Creates an RGBA8 texture with linear filtering + clamp-to-edge.
GLuint createTexture(int width, int height, GLint internalFormat = GL_RGBA8, GLenum format = GL_RGBA);
// Creates an FBO with `colorTex` attached to COLOR_ATTACHMENT0. Returns 0 on failure.
GLuint createFbo(GLuint colorTex, int width, int height);
void destroyTexture(GLuint& tex);
void destroyFbo(GLuint& fbo);

GLint uniform(GLuint program, const char* name);
void setInt(GLuint program, const char* name, int v);
void setFloat(GLuint program, const char* name, float v);
void setVec2(GLuint program, const char* name, float x, float y);
void setVec3(GLuint program, const char* name, float x, float y, float z);

// Draws a fullscreen triangle (uses gl_VertexID, no vertex buffer required).
void drawFullscreenTriangle();

// Saves/restores the GL state SkyNox touches so the game never sees a modified pipeline.
struct GlStateGuard {
    GLint fbo = 0, viewport[4] = {0, 0, 0, 0}, program = 0, activeTexture = 0, tex2d = 0, vao = 0;
    GLint blend = 0, depthTest = 0, scissorTest = 0, cullFace = 0, blendSrc = 0, blendDst = 0;
    GLboolean depthMask = GL_TRUE;
    GLboolean colorMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    bool valid = false;
    GlStateGuard();
    ~GlStateGuard();
};

} // namespace skynox::gl
