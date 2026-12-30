#pragma once

namespace skynox::shaders {

inline constexpr const char* kFullscreenVertex = R"GLSL(#version 300 es
precision highp float;
out vec2 vUv;
void main() {
    // Fullscreen triangle generated from gl_VertexID (no vertex buffer needed).
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

} // namespace skynox::shaders
