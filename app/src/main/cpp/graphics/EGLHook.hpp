#pragma once

namespace skynox {

// Hooks eglSwapBuffers in libEGL.so. Every frame, just before the buffer is presented, it:
//   1. queries the surface size and updates runtime state,
//   2. ticks all enabled modules (which fills g_postfx and HUD data),
//   3. runs the GLES3 post-processing chain,
//   4. renders the in-game HUD, floating chip and Dear ImGui ClickGUI/HUD editor,
//   5. services screenshot requests and the FPS limiter,
//   6. swaps the buffers through the original EGL function.
class EGLHook {
public:
    static bool install();
    static void uninstall();
    static bool installed();
    // Resets per-surface timing so the first frame after a surface change does not produce a
    // giant delta time (which would corrupt motion blur and FPS statistics).
    static void resetFrameTiming();

    // Preview-host gating. Inside Minecraft's process every swap belongs to the game, so the hook
    // stays unregistered and processes all frames. Inside the SkyNox preview host the process
    // also contains Android's HWUI renderer, whose swaps must pass through untouched: the GL
    // thread of the preview surface calls setHostThread(true) once and only that thread is
    // processed until setHostThread(false).
    static void setHostThread(bool enabled);
};

} // namespace skynox
