#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "modules/Module.hpp"

namespace skynox {

// Owns every module instance, drives their tick hooks, and persists module state through
// ConfigManager profiles.
class ModuleManager {
public:
    static ModuleManager& get();

    void init();
    void add(std::unique_ptr<Module> module);

    Module* find(const std::string& id);
    const std::vector<std::unique_ptr<Module>>& modules() const { return modules_; }
    std::vector<Module*> modulesInCategory(int categoryIndex) const; // -1 = all
    int enabledCount() const;

    bool setEnabled(Module* module, bool on, bool persist = true);
    bool setEnabled(const std::string& id, bool on, bool persist = true);
    bool engineReady(const Module* module) const;

    // Clears postfx settings, then ticks every active module. Called once per frame on the GL thread.
    void tick(float dt);

    // Module state (modules have already been ticked this frame).
    std::string serializeState() const;
    void applyState(const std::string& json);
    void resetAllState();

    // Profiles
    void ensureDefaultProfiles();
    bool loadProfile(const std::string& name);
    void saveActive();
    void saveProfileAs(const std::string& name);
    void createProfile(const std::string& name, const std::string& base);
    bool deleteProfile(const std::string& name);
    void clearAllModifiers();
    static std::vector<std::string> presetNames() { return {"PvP", "Survival", "Low-End FPS", "Cinematic"}; }

    // CLOCK: monotonic milliseconds used by the chroma colour animation (defaults to the latest
    // steady_clock reading when unset).
    void setChromaClock(int64_t nowMs);

    // Applies per-server profile when the active server changes (no-op without engine data).
    void onServerChanged(const std::string& server);

private:
    ModuleManager() = default;
    std::vector<std::unique_ptr<Module>> modules_;
    bool initialized_ = false;
    std::string lastServer_;
    int64_t chromaClockMs_ = 0;
};

} // namespace skynox
