#include "modules/Module.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/ModuleRegistrars.hpp"
#include "graphics/PostFX/PostFxPasses.hpp"
#include "core/GameState.hpp"
#include "core/Logger.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <dlfcn.h>
#include <thread>

namespace skynox {
namespace {

// =============================================================================================
// Functional performance modules
// =============================================================================================

// Enforces an FPS cap inside the eglSwapBuffers hook (sleeps the shortfall of each frame).
class MaxFps : public Module {
public:
    std::string id() const override { return "maxfps"; }
    std::string name() const override { return "Max FPS / Frame Limiter"; }
    std::string description() const override { return "Caps frames per second to save battery and reduce heat"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addEnum("limit", "Target FPS", 2, {"30", "45", "60", "90", "120", "Unlimited"});
        addBool("battery_saver", "Battery Saver (drop to 30 when < 20%)", false);
    }
    void onDisable() override { g_rt.fpsLimit.store(-1); }
    void onTick(float) override {
        static const int kLimits[6] = {30, 45, 60, 90, 120, 0};
        int mode = std::clamp(getInt("limit", 2), 0, 5);
        int limit = kLimits[mode];
        if (getBool("battery_saver", false) && g_rt.batteryPct.load() >= 0 && g_rt.batteryPct.load() < 20 &&
            !g_rt.charging.load() && (limit == 0 || limit > 30)) {
            limit = 30;
        }
        g_rt.fpsLimit.store(limit);
    }
};

// Drops heavy post-processing and caps FPS when the battery gets hot.
class ThermalGuard : public Module {
public:
    std::string id() const override { return "thermalguard"; }
    std::string name() const override { return "Thermal Auto-Throttle Guard"; }
    std::string description() const override { return "Automatically disables bloom / motion blur and trims FPS when the device heats up"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addFloat("warn_temp", "Warn Temperature", 40.0f, 35.0f, 48.0f, "C");
        addFloat("throttle_temp", "Throttle Temperature", 43.0f, 38.0f, 52.0f, "C");
        addBool("drop_postfx", "Disable Heavy Post-FX When Hot", true);
        addInt("cap_fps", "Fallback FPS Cap", 45, 24, 60, "fps");
    }
    void onDisable() override { throttling_ = false; }
    void onTick(float) override {
        float temp = g_rt.batteryTempDeciC.load() / 10.0f;
        if (g_rt.batteryTempDeciC.load() <= 0) return; // no sensor
        float throttleAt = getFloat("throttle_temp", 43.0f);
        float warnAt = getFloat("warn_temp", 40.0f);
        if (!throttling_ && temp >= throttleAt) {
            throttling_ = true;
            SX_LOGW("ThermalGuard: %.1fC >= %.1fC, throttling", temp, throttleAt);
        } else if (throttling_ && temp <= warnAt) {
            throttling_ = false;
            SX_LOGI("ThermalGuard: cooled to %.1fC, restoring", temp);
        }
        if (!throttling_) return;
        // Runs after visual modules in registration order, so clearing g_postfx here overrides them
        // for this frame.
        if (getBool("drop_postfx", true)) {
            g_postfx.motionBlur = false;
            g_postfx.bloom = false;
            g_postfx.sharpen = false;
            g_postfx.chroma = false;
            g_postfx.vignette = false;
            g_postfx.colorGrade = false;
        }
        int cap = std::clamp(getInt("cap_fps", 45), 24, 60);
        int cur = g_rt.fpsLimit.load();
        if (cur <= 0 || cur > cap) g_rt.fpsLimit.store(cap);
    }
private:
    bool throttling_ = false;
};

// Periodically asks the C allocator to return free pages to the OS.
class MemoryCleaner : public Module {
public:
    std::string id() const override { return "memorycleaner"; }
    std::string name() const override { return "Memory Cleaner / GC"; }
    std::string description() const override { return "Periodic cache purge and allocator trim to reduce RAM pressure"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addInt("interval", "Cleanup Interval", 60, 15, 300, "s");
        addBool("on_enable", "Clean Immediately On Enable", true);
    }
    bool hasAction() const override { return true; }
    void onAction() override { clean(); }
    void onEnable() override {
        timer_ = 0.0f;
        if (getBool("on_enable", true)) clean();
    }
    void onTick(float dt) override {
        timer_ += dt;
        float interval = static_cast<float>(std::max(15, getInt("interval", 60)));
        if (timer_ >= interval) {
            timer_ = 0.0f;
            clean();
        }
    }
    static void clean() {
        using TrimFn = int (*)(int);
        using MalloptFn = int (*)(int, int);
        static auto trim = reinterpret_cast<TrimFn>(dlsym(RTLD_DEFAULT, "malloc_trim"));
        static auto mallopt = reinterpret_cast<MalloptFn>(dlsym(RTLD_DEFAULT, "mallopt"));
        int purged = 0;
        if (trim) purged += trim(0) > 0 ? 1 : 0;
#if defined(M_PURGE)
        if (mallopt) purged += mallopt(M_PURGE, 0) > 0 ? 1 : 0;
#endif
        SX_LOGI("MemoryCleaner: trim=%s mallopt=%s result=%d", trim ? "yes" : "no", mallopt ? "yes" : "no", purged);
    }
private:
    float timer_ = 0.0f;
};

// One-tap preset: enables the frame limiter, thermal guard and memory cleaner and switches off
// every post-processing effect (keeps the visual mods' configured values intact).
class FpsBoost : public Module {
public:
    std::string id() const override { return "fpsboost"; }
    std::string name() const override { return "FPS Boost Preset"; }
    std::string description() const override { return "One-tap: 60 FPS cap, thermal guard, memory cleaner and all post-FX off"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addInt("fps_cap", "FPS Cap", 60, 30, 120, "fps");
        addBool("thermal_guard", "Enable Thermal Guard", true);
        addBool("memory_cleaner", "Enable Memory Cleaner", true);
    }
    void onEnable() override {
        auto& mm = ModuleManager::get();
        static const char* kPostFx[] = {"motionblur", "bloom", "colorgrading", "sharpen", "vignette",
                                        "chromaticaberration", "fullbright", "screenaspect"};
        for (const char* id : kPostFx) mm.setEnabled(id, false, false);
        if (Module* fps = mm.find("maxfps")) {
            int cap = std::clamp(getInt("fps_cap", 60), 30, 120);
            // Map to the nearest enum entry.
            Setting* s = fps->findSetting("limit");
            if (s) {
                static const int kLimits[6] = {30, 45, 60, 90, 120, 0};
                int best = 0, bestDiff = 1 << 30;
                for (int i = 0; i < 5; ++i) {
                    int d = std::abs(kLimits[i] - cap);
                    if (d < bestDiff) { bestDiff = d; best = i; }
                }
                s->i = best;
            }
            mm.setEnabled(fps, true, false);
        }
        if (getBool("thermal_guard", true)) mm.setEnabled("thermalguard", true, false);
        if (getBool("memory_cleaner", true)) mm.setEnabled("memorycleaner", true, false);
        mm.saveActive();
        SX_LOGI("FpsBoost: applied (cap %d FPS)", getInt("fps_cap", 60));
    }
};

// =============================================================================================
// Engine-gated performance modules (need version-matched engine signatures to change the
// renderer itself; they never touch memory without a resolved signature).
// =============================================================================================

class RenderScale : public EngineModule {
public:
    std::string id() const override { return "renderscale"; }
    std::string name() const override { return "Render Scale Slider"; }
    std::string description() const override { return "Dynamic framebuffer resolution scaling (50%-100%) for large FPS gains"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addFloat("scale", "Render Scale", 80.0f, 50.0f, 100.0f, "%");
        addBool("cas", "Pair With CAS Sharpen", true);
    }
};

class EntityCulling : public EngineModule {
public:
    std::string id() const override { return "entitycull"; }
    std::string name() const override { return "Entity Distance Culling"; }
    std::string description() const override { return "Skip rendering distant non-essential entities and item frames"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addFloat("radius", "Cull Radius", 32.0f, 8.0f, 96.0f, "blocks");
        addBool("item_frames", "Cull Item Frames", true);
        addBool("armor_stands", "Cull Armor Stands", true);
        addBool("keep_players", "Never Cull Players", true);
    }
};

class ParticleBudget : public EngineModule {
public:
    std::string id() const override { return "particlebudget"; }
    std::string name() const override { return "Particle Budget Limiter"; }
    std::string description() const override { return "Hard cap on simultaneously active particles to prevent lag spikes"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addInt("max_particles", "Max Particles", 400, 50, 2000, "particles");
        addBool("combat_priority", "Prioritise Combat Particles", true);
    }
};

class BlockEntityOptimizer : public EngineModule {
public:
    std::string id() const override { return "blockentityoptimizer"; }
    std::string name() const override { return "Block Entity Optimizer"; }
    std::string description() const override { return "Throttle rendering/updates of distant chests, signs, banners and skulls"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addFloat("distance", "Optimise Beyond", 24.0f, 8.0f, 80.0f, "blocks");
        addInt("update_rate", "Update Rate", 20, 1, 60, "Hz");
    }
};

class FastClouds : public EngineModule {
public:
    std::string id() const override { return "fastclouds"; }
    std::string name() const override { return "Fast Clouds / No Clouds"; }
    std::string description() const override { return "Force lightweight flat clouds or remove them entirely"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override { addEnum("mode", "Cloud Mode", 1, {"Off", "Fast Flat", "Fancy"}); }
};

class SmoothChunkFade : public EngineModule {
public:
    std::string id() const override { return "chunkfade"; }
    std::string name() const override { return "Chunk Fade Control"; }
    std::string description() const override { return "Instant chunk pop-in or configurable smooth fade time"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addEnum("mode", "Mode", 0, {"Instant", "Fast", "Smooth", "Vanilla"});
        addFloat("fade_seconds", "Fade Time", 0.25f, 0.05f, 2.0f, "s");
    }
};

class MipmapBias : public EngineModule {
public:
    std::string id() const override { return "mipmapbias"; }
    std::string name() const override { return "Texture Mipmap Bias"; }
    std::string description() const override { return "Tune texture sharpness vs. GPU bandwidth (Mali / Adreno friendly)"; }
    Category category() const override { return Category::Performance; }
    void onRegister() override {
        addFloat("bias", "LOD Bias", -0.5f, -3.0f, 2.0f);
        addBool("anisotropic", "Anisotropic Filtering", false);
    }
};

} // namespace

void registerPerformanceModules(ModuleManager& m) {
    m.add(std::make_unique<MaxFps>());
    m.add(std::make_unique<ThermalGuard>());
    m.add(std::make_unique<MemoryCleaner>());
    m.add(std::make_unique<FpsBoost>());
    m.add(std::make_unique<RenderScale>());
    m.add(std::make_unique<EntityCulling>());
    m.add(std::make_unique<ParticleBudget>());
    m.add(std::make_unique<BlockEntityOptimizer>());
    m.add(std::make_unique<FastClouds>());
    m.add(std::make_unique<SmoothChunkFade>());
    m.add(std::make_unique<MipmapBias>());
}

} // namespace skynox
