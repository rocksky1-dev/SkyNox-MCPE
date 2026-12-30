#include "graphics/EGLHook.hpp"
#include "graphics/ShaderPipeline.hpp"
#include "graphics/ScreenshotCapture.hpp"
#include "ui/ImGuiRenderer.hpp"
#include "core/GameState.hpp"
#include "core/HookManager.hpp"
#include "core/InputInterceptor.hpp"
#include "core/Logger.hpp"
#include "modules/ModuleManager.hpp"

#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

namespace skynox {
namespace {

using SwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);

SwapBuffersFn g_origSwap = nullptr;
std::atomic<bool> g_installed{false};
thread_local bool t_inSwap = false;

// Preview-host gating: empty in the in-game case (every swap is processed), otherwise only the
// thread that called setHostThread(true) is processed.
std::atomic<bool> g_hostThreadRegistered{false};
thread_local bool t_isHostThread = false;

// Frame timing state (GL thread only).
int64_t g_lastFrameNs = 0;
int64_t g_lastStatsNs = 0;
float g_fpsEma = 0.0f;
float g_frameMsMinWindow = 1000.0f;
int g_slowFrames = 0;
int g_tickCounter = 0;

inline int64_t nowNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

void resetTiming() {
    g_lastFrameNs = 0;
    g_lastStatsNs = 0;
    g_fpsEma = 0.0f;
    g_frameMsMinWindow = 1000.0f;
    g_slowFrames = 0;
}

void updateStats(int64_t now, float dt) {
    // FPS is an exponential moving average weighted so it settles in about half a second.
    float inst = dt > 0.0001f ? 1.0f / dt : 0.0f;
    if (g_fpsEma <= 0.0f) g_fpsEma = inst;
    else g_fpsEma = g_fpsEma * 0.9f + inst * 0.1f;
    g_rt.fps.store(static_cast<int>(g_fpsEma + 0.5f));
    g_rt.frameMs.store(dt * 1000.0f);

    // 1% low: worst frame time in a rolling one-second window, refreshed once per second.
    if (dt > 0.0f) {
        if (dt < g_frameMsMinWindow) g_frameMsMinWindow = dt;
        if (now - g_lastStatsNs >= 1000000000LL) {
            float worstMs = g_frameMsMinWindow * 1000.0f;
            // Instantaneous FPS of the slowest frame; smoothed to avoid jumpy readouts.
            float low = worstMs > 0.01f ? 1000.0f / worstMs : 0.0f;
            float prev = g_rt.fps1Low.load();
            g_rt.fps1Low.store(prev <= 0.0f ? low : prev * 0.6f + low * 0.4f);
            g_frameMsMinWindow = 1000.0f;
            // Cheap per-second maintenance: battery, memory, RSS.
            refreshDeviceStats();
            g_lastStatsNs = now;
        }
    }
}

EGLBoolean hook_eglSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    if (t_inSwap) return g_origSwap ? g_origSwap(dpy, surface) : EGL_FALSE;
    // Preview host: swaps from every other thread (HWUI/RenderThread) pass straight through.
    if (g_hostThreadRegistered.load() && !t_isHostThread) {
        return g_origSwap ? g_origSwap(dpy, surface) : EGL_FALSE;
    }
    t_inSwap = true;
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{t_inSwap};

    if (!g_origSwap) return EGL_FALSE;

    EGLint width = 0, height = 0;
    if (!eglQuerySurface(dpy, surface, EGL_WIDTH, &width) || !eglQuerySurface(dpy, surface, EGL_HEIGHT, &height) ||
        width <= 0 || height <= 0) {
        return g_origSwap(dpy, surface);
    }

    const int64_t now = nowNs();
    float dt = 0.016f;
    if (g_lastFrameNs != 0) {
        dt = static_cast<float>(static_cast<double>(now - g_lastFrameNs) / 1e9);
        // A long pause (app switched to background, debugger break) should not be treated as a
        // real frame: clamp and reset motion-blur history instead.
        if (dt > 0.25f) {
            dt = 0.25f;
            g_rt.frameMs.store(16.7f);
        }
    }
    g_lastFrameNs = now;

    const int prevW = g_rt.screenW.exchange(width);
    const int prevH = g_rt.screenH.exchange(height);
    if (prevW != width || prevH != height) {
        ImGuiRenderer::get().onSurfaceResized(width, height);
        g_rt.frameMs.store(16.7f);
    }
    g_rt.frameCount.fetch_add(1);
    if (g_rt.sessionStartMs.load() == 0) g_rt.sessionStartMs.store(now / 1000000LL);

    updateStats(now, dt);

    // 1. Tick modules so they can update state and fill the post-FX request block.
    const float clampedDt = std::min(dt, 0.1f);
    ModuleManager::get().setChromaClock(now / 1000000LL);
    ModuleManager::get().tick(clampedDt);
    InputInterceptor::tick(now / 1000000LL);

    // 2. GLES3 post-processing on the finished game frame.
    ShaderPipeline::get().render(g_postfx, width, height, dt * 1000.0f);

    // 3. HUD, chip, ClickGUI, HUD editor and modal panels (all inside the same EGL surface).
    ImGuiRenderer::get().renderFrame(width, height, dt);

    // 4. Screenshots capture the composed frame (game + post-FX + HUD + UI).
    if (g_rt.screenshotRequested.exchange(false)) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        ScreenshotCapture::captureDefaultFramebuffer(width, height, true, "skynox");
    }

    // 5. Frame limiter: wait out the remaining budget before presenting.
    const int limit = g_rt.fpsLimit.load();
    if (limit > 0) {
        const int64_t budgetNs = 1000000000LL / limit;
        const int64_t elapsed = nowNs() - now;
        if (elapsed < budgetNs) {
            std::this_thread::sleep_for(std::chrono::nanoseconds(budgetNs - elapsed));
        }
    }

    return g_origSwap(dpy, surface);
}

} // namespace

bool EGLHook::install() {
    if (g_installed.load()) return true;
    bool ok = HookManager::installSymbol("libEGL.so", "eglSwapBuffers", reinterpret_cast<void*>(&hook_eglSwapBuffers),
                                         reinterpret_cast<void**>(&g_origSwap));
    g_installed.store(ok);
    resetTiming();
    if (ok) SX_LOGI("EGLHook: eglSwapBuffers hooked");
    else SX_LOGE("EGLHook: failed to hook eglSwapBuffers");
    return ok;
}

void EGLHook::uninstall() {
    if (!g_installed.exchange(false)) return;
    HookManager::remove(reinterpret_cast<void*>(&hook_eglSwapBuffers));
    g_origSwap = nullptr;
    g_hostThreadRegistered.store(false);
}

bool EGLHook::installed() {
    return g_installed.load();
}

void EGLHook::resetFrameTiming() {
    resetTiming();
}

void EGLHook::setHostThread(bool enabled) {
    t_isHostThread = enabled;
    if (enabled) {
        g_hostThreadRegistered.store(true);
        resetTiming();
    } else {
        g_hostThreadRegistered.store(false);
    }
}

} // namespace skynox
