#include "modules/ModuleManager.hpp"
#include "modules/ModuleRegistrars.hpp"
#include "core/ConfigManager.hpp"
#include "core/Logger.hpp"
#include "core/PatternScanner.hpp"
#include "graphics/PostFX/PostFxPasses.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <nlohmann/json.hpp>

namespace skynox {

PostFxSettings g_postfx;

namespace {
void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
    h = h - floorf(h);
    float i = floorf(h * 6.0f);
    float f = h * 6.0f - i;
    float p = v * (1.0f - s);
    float q = v * (1.0f - f * s);
    float t = v * (1.0f - (1.0f - f) * s);
    switch (static_cast<int>(i) % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
}
} // namespace

namespace {
nlohmann::json settingToJson(const Setting& s) {
    switch (s.type) {
        case SettingType::Bool: return s.b;
        case SettingType::Int: return s.i;
        case SettingType::Float: return s.f;
        case SettingType::Color: return nlohmann::json::array({s.color.r, s.color.g, s.color.b, s.color.a});
        case SettingType::Enum: return s.i;
        case SettingType::String: return s.s;
    }
    return nullptr;
}

void jsonToSetting(Setting& s, const nlohmann::json& v) {
    try {
        switch (s.type) {
            case SettingType::Bool:
                if (v.is_boolean()) s.b = v.get<bool>();
                break;
            case SettingType::Int:
                if (v.is_number()) s.i = std::clamp(v.get<int>(), static_cast<int>(s.minVal), static_cast<int>(s.maxVal));
                break;
            case SettingType::Float:
                if (v.is_number()) s.f = std::clamp(v.get<float>(), s.minVal, s.maxVal);
                break;
            case SettingType::Color:
                if (v.is_array() && v.size() == 4) {
                    s.color.r = std::clamp(v[0].get<float>(), 0.0f, 1.0f);
                    s.color.g = std::clamp(v[1].get<float>(), 0.0f, 1.0f);
                    s.color.b = std::clamp(v[2].get<float>(), 0.0f, 1.0f);
                    s.color.a = std::clamp(v[3].get<float>(), 0.0f, 1.0f);
                }
                break;
            case SettingType::Enum:
                if (v.is_number_integer()) {
                    s.i = std::clamp(v.get<int>(), 0, s.options.empty() ? 0 : static_cast<int>(s.options.size()) - 1);
                }
                break;
            case SettingType::String:
                if (v.is_string()) s.s = v.get<std::string>();
                break;
        }
    } catch (const std::exception&) {
        // Ignore malformed individual values; defaults remain.
    }
}

nlohmann::json hudToJson(const HudTransform& h) {
    return nlohmann::json{{"anchor", h.anchor}, {"x", h.x}, {"y", h.y}, {"scale", h.scale},
                          {"opacity", h.opacity}, {"radius", h.radius}, {"borderWidth", h.borderWidth},
                          {"chroma", h.chroma}, {"textShadow", h.textShadow}, {"hidden", h.hiddenInEditor}};
}

void jsonToHud(HudTransform& h, const nlohmann::json& j) {
    if (!j.is_object()) return;
    h.anchor = std::clamp(j.value("anchor", h.anchor), 0, 8);
    h.x = j.value("x", h.x);
    h.y = j.value("y", h.y);
    h.scale = std::clamp(j.value("scale", h.scale), 0.5f, 2.5f);
    h.opacity = std::clamp(j.value("opacity", h.opacity), 0.0f, 1.0f);
    h.radius = std::clamp(j.value("radius", h.radius), 0.0f, 24.0f);
    h.borderWidth = std::clamp(j.value("borderWidth", h.borderWidth), 0.0f, 4.0f);
    h.chroma = j.value("chroma", h.chroma);
    h.textShadow = j.value("textShadow", h.textShadow);
    h.hiddenInEditor = j.value("hidden", h.hiddenInEditor);
}

// Preset definitions: which modules are enabled and which settings are overridden.
struct PresetEntry { const char* id; const char* setting; double value; };
struct PresetDef { const char* name; std::vector<const char*> enable; std::vector<PresetEntry> settings; };

const std::vector<PresetDef>& presets() {
    static const std::vector<PresetDef> kPresets = {
        {"PvP",
         {"fullbright", "motionblur", "colorgrading", "sharpen", "crosshair", "fpscounter", "cpscounter", "keystrokes", "pingdisplay", "watermark", "togglesprint", "combocounter"},
         {{"fullbright", "strength", 3.0}, {"motionblur", "intensity", 0.22}, {"colorgrading", "saturation", 1.18},
          {"colorgrading", "contrast", 1.06}, {"sharpen", "sharpness", 0.35}}},
        {"Survival",
         {"fullbright", "zoom", "coordinates", "directions", "biome", "clock", "armorhud", "statuseffects", "watermark", "screenshot"},
         {{"fullbright", "strength", 2.0}, {"zoom", "level", 4.0}}},
        {"Low-End FPS",
         {"fpscounter", "cpscounter", "watermark", "maxfps", "memorycleaner", "thermalguard"},
         {{"maxfps", "limit", 2}}},
        {"Cinematic",
         {"motionblur", "bloom", "colorgrading", "vignette", "sharpen", "watermark"},
         {{"motionblur", "intensity", 0.55}, {"motionblur", "quality", 2}, {"colorgrading", "saturation", 0.9},
          {"colorgrading", "contrast", 1.08}, {"colorgrading", "warmth", 0.25}, {"sharpen", "sharpness", 0.2},
          {"vignette", "intensity", 0.45}}},
    };
    return kPresets;
}
} // namespace

ModuleManager& ModuleManager::get() {
    static ModuleManager instance;
    return instance;
}

void ModuleManager::add(std::unique_ptr<Module> module) {
    module->onRegister();
    module->defaults = module->settings;
    modules_.push_back(std::move(module));
}

void ModuleManager::init() {
    if (initialized_) return;
    initialized_ = true;
    registerVisualModules(*this);
    registerHudModules(*this);
    registerPerformanceModules(*this);
    registerPvpModules(*this);
    registerUtilityModules(*this);
    SX_LOGI("ModuleManager: %zu modules registered", modules_.size());

    ensureDefaultProfiles();
    const std::string active = ConfigManager::get().activeProfile();
    if (!ConfigManager::get().hasProfile(active)) {
        ConfigManager::get().setActiveProfile("Default");
        saveActive();
    } else {
        loadProfile(active);
    }
}

Module* ModuleManager::find(const std::string& id) {
    for (auto& m : modules_) {
        if (m->id() == id) return m.get();
    }
    return nullptr;
}

std::vector<Module*> ModuleManager::modulesInCategory(int categoryIndex) const {
    std::vector<Module*> out;
    for (const auto& m : modules_) {
        if (categoryIndex < 0 || static_cast<int>(m->category()) == categoryIndex) out.push_back(m.get());
    }
    return out;
}

int ModuleManager::enabledCount() const {
    int n = 0;
    for (const auto& m : modules_) n += m->enabled ? 1 : 0;
    return n;
}

bool ModuleManager::engineReady(const Module* module) const {
    if (!module) return false;
    if (!module->requiresEngine()) return true;
    return g_game.engineHooked.load();
}

bool ModuleManager::setEnabled(Module* module, bool on, bool persist) {
    if (!module) return false;
    if (module->enabled == on) return true;
    module->enabled = on;
    if (on) {
        module->onEnable();
        if (module->requiresEngine() && !g_game.engineHooked.load()) {
            SX_LOGW("Module '%s' needs an engine signature that is not available for this game version; "
                    "it stays enabled but inactive.", module->id().c_str());
        }
    } else {
        module->onDisable();
    }
    if (persist) saveActive();
    return true;
}

bool ModuleManager::setEnabled(const std::string& id, bool on, bool persist) {
    return setEnabled(find(id), on, persist);
}

void ModuleManager::tick(float dt) {
    g_postfx = PostFxSettings{};
    g_rt.zoomFactor.store(1.0f);
    g_rt.screenAspectScale.store(1.0f);
    g_rt.fpsLimit.store(-1);

    // Chroma colour settings: advance hue once per frame so "Chroma ON" colours stay in sync
    // across every module that reads them (works while the ClickGUI is closed).
    int64_t startMs = g_rt.sessionStartMs.load();
    if (startMs <= 0) {
        startMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        g_rt.sessionStartMs.store(startMs);
    }
    const int64_t clockMs = chromaClockMs_ > 0 ? chromaClockMs_ : std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const float elapsed = static_cast<float>(clockMs - startMs) * 0.001f;
    bool anyChroma = false;
    for (auto& m : modules_) {
        if (!m->enabled) continue;
        for (auto& s : m->settings) {
            if (s.type != SettingType::Color || !s.chroma) continue;
            float h = fmodf(elapsed * 0.14f, 1.0f);
            if (h < 0.0f) h += 1.0f;
            float r, g, b;
            hsvToRgb(h, 0.82f, 1.0f, r, g, b);
            s.color.r = r;
            s.color.g = g;
            s.color.b = b;
            m->onSettingChanged(s.id);
            anyChroma = true;
        }
    }
    (void)anyChroma;

    for (auto& m : modules_) {
        if (!m->enabled) continue;
        if (m->requiresEngine() && !g_game.engineHooked.load()) continue;
        m->onTick(dt);
    }
    // Per-server auto profile. Only fires when the engine bridge provides a server address.
    if (g_game.serverValid.load()) {
        std::string srv = gameGetText(GameText::Server);
        if (!srv.empty() && srv != lastServer_) onServerChanged(srv);
    }
}

void ModuleManager::setChromaClock(int64_t nowMs) {
    chromaClockMs_ = nowMs;
}

void ModuleManager::onServerChanged(const std::string& server) {
    lastServer_ = server;
    const std::string target = ConfigManager::get().perServerProfile(server);
    if (target.empty() || target == ConfigManager::get().activeProfile()) return;
    if (!ConfigManager::get().hasProfile(target)) return;
    SX_LOGI("Per-server profile: '%s' -> '%s'", server.c_str(), target.c_str());
    loadProfile(target);
}

std::string ModuleManager::serializeState() const {
    nlohmann::json root;
    root["modules"] = nlohmann::json::object();
    for (const auto& m : modules_) {
        nlohmann::json jm;
        jm["enabled"] = m->enabled;
        jm["keybindEnabled"] = m->keybindEnabled;
        jm["keyCode"] = m->keyCode;
        jm["touchButton"] = m->touchButton;
        nlohmann::json js = nlohmann::json::object();
        nlohmann::json chroma = nlohmann::json::object();
        for (const auto& s : m->settings) {
            js[s.id] = settingToJson(s);
            if (s.type == SettingType::Color && s.chroma) chroma[s.id] = true;
        }
        jm["settings"] = js;
        jm["chroma"] = chroma;
        if (m->isHudModule()) jm["hud"] = hudToJson(m->hud);
        root["modules"][m->id()] = jm;
    }
    return root.dump();
}

void ModuleManager::resetAllState() {
    for (auto& m : modules_) {
        if (m->enabled) m->onDisable();
        m->enabled = false;
        m->keybindEnabled = false;
        m->keyCode = 0;
        m->touchButton = false;
        m->settings = m->defaults;
        m->hud = HudTransform{};
    }
}

void ModuleManager::applyState(const std::string& json) {
    resetAllState();
    if (json.empty()) return;
    try {
        nlohmann::json root = nlohmann::json::parse(json);
        if (!root.contains("modules") || !root["modules"].is_object()) return;
        const auto& mods = root["modules"];
        for (const auto& m : modules_) {
            if (!mods.contains(m->id())) continue;
            const auto& jm = mods[m->id()];
            if (!jm.is_object()) continue;
            m->keybindEnabled = jm.value("keybindEnabled", false);
            m->keyCode = jm.value("keyCode", 0);
            m->touchButton = jm.value("touchButton", false);
            if (jm.contains("settings") && jm["settings"].is_object()) {
                for (auto& s : m->settings) {
                    if (jm["settings"].contains(s.id)) jsonToSetting(s, jm["settings"][s.id]);
                }
            }
            if (jm.contains("chroma") && jm["chroma"].is_object()) {
                for (auto& s : m->settings) {
                    if (s.type == SettingType::Color) s.chroma = jm["chroma"].value(s.id, false);
                }
            }
            if (m->isHudModule() && jm.contains("hud")) jsonToHud(m->hud, jm["hud"]);
            bool want = jm.value("enabled", false);
            if (want) {
                m->enabled = true;
                m->onEnable();
            }
        }
    } catch (const std::exception& e) {
        SX_LOGE("ModuleManager: applyState failed: %s", e.what());
    }
}

void ModuleManager::clearAllModifiers() {
    for (auto& m : modules_) {
        if (!m->enabled) continue;
        // Keep only the light HUD modules that do not touch rendering or the engine.
        static const char* kSafe[] = {"fpscounter", "watermark", "clock", "ramusage", "batterytemp",
                                      "keystrokes", "cpscounter", "screenshot", "profiles", "notes", "serverpinger", "crashlog", "calculator"};
        bool keep = false;
        for (const char* s : kSafe) {
            if (m->id() == s) { keep = true; break; }
        }
        if (!keep) {
            m->enabled = false;
            m->onDisable();
        }
    }
    g_postfx = PostFxSettings{};
}

void ModuleManager::ensureDefaultProfiles() {
    auto& cfg = ConfigManager::get();
    if (!cfg.hasProfile("Default")) cfg.putProfile("Default", "{\"modules\":{}}");

    for (const auto& preset : presets()) {
        if (cfg.hasProfile(preset.name)) continue;
        // Build from a clean slate without disturbing the currently active in-memory state.
        nlohmann::json root;
        root["modules"] = nlohmann::json::object();
        for (const auto& m : modules_) {
            nlohmann::json jm;
            jm["enabled"] = false;
            nlohmann::json js = nlohmann::json::object();
            for (const auto& s : m->settings) js[s.id] = settingToJson(s);
            jm["settings"] = js;
            root["modules"][m->id()] = jm;
        }
        auto applyOverrides = [&](const std::vector<PresetEntry>& entries) {
            for (const auto& e : entries) {
                if (!root["modules"].contains(e.id)) continue;
                auto& jm = root["modules"][e.id];
                for (const auto& m : modules_) {
                    if (m->id() != e.id) continue;
                    for (const auto& s : m->settings) {
                        if (s.id != e.setting) continue;
                        if (s.type == SettingType::Int) jm["settings"][s.id] = static_cast<int>(e.value);
                        else if (s.type == SettingType::Bool) jm["settings"][s.id] = (e.value != 0.0);
                        else jm["settings"][s.id] = e.value;
                    }
                }
            }
        };
        applyOverrides(preset.settings);
        for (const char* id : preset.enable) {
            if (root["modules"].contains(id)) root["modules"][id]["enabled"] = true;
        }
        // Low-End FPS keeps every post-processing effect off.
        if (std::string(preset.name) == "Low-End FPS") {
            for (const char* id : {"fullbright", "motionblur", "bloom", "colorgrading", "sharpen", "vignette", "chromaticaberration"}) {
                if (root["modules"].contains(id)) root["modules"][id]["enabled"] = false;
            }
        }
        cfg.putProfile(preset.name, root.dump());
    }
    cfg.save();
}

bool ModuleManager::loadProfile(const std::string& name) {
    auto& cfg = ConfigManager::get();
    std::string json = cfg.profileJson(name);
    if (json.empty()) {
        SX_LOGW("ModuleManager: profile '%s' not found", name.c_str());
        return false;
    }
    applyState(json);
    cfg.setActiveProfile(name);
    cfg.save();
    SX_LOGI("ModuleManager: loaded profile '%s' (%d modules enabled)", name.c_str(), enabledCount());
    return true;
}

void ModuleManager::saveActive() {
    auto& cfg = ConfigManager::get();
    cfg.putProfile(cfg.activeProfile(), serializeState());
    cfg.save();
}

void ModuleManager::saveProfileAs(const std::string& name) {
    if (name.empty()) return;
    auto& cfg = ConfigManager::get();
    cfg.putProfile(name, serializeState());
    cfg.setActiveProfile(name);
    cfg.save();
    SX_LOGI("ModuleManager: saved profile '%s'", name.c_str());
}

void ModuleManager::createProfile(const std::string& name, const std::string& base) {
    if (name.empty()) return;
    auto& cfg = ConfigManager::get();
    if (base.empty()) {
        cfg.putProfile(name, serializeState());
    } else {
        std::string json = cfg.profileJson(base);
        cfg.putProfile(name, json.empty() ? "{\"modules\":{}}" : json);
    }
    cfg.save();
}

bool ModuleManager::deleteProfile(const std::string& name) {
    auto& cfg = ConfigManager::get();
    if (name == "Default") return false;
    if (!cfg.deleteProfile(name)) return false;
    if (cfg.activeProfile() == name) {
        loadProfile(cfg.activeProfile());
    } else {
        cfg.save();
    }
    return true;
}

} // namespace skynox
