#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "core/GameState.hpp"

namespace skynox {

enum class Category { Visual, HUD, Performance, PvP, Utility };

inline const char* categoryName(Category c) {
    switch (c) {
        case Category::Visual: return "Visual";
        case Category::HUD: return "HUD";
        case Category::Performance: return "Performance";
        case Category::PvP: return "PvP";
        default: return "Utility";
    }
}

struct Color4 {
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

enum class SettingType { Bool, Int, Float, Color, Enum, String };

struct Setting {
    std::string id;
    std::string label;
    SettingType type = SettingType::Bool;
    bool b = false;
    int i = 0;
    float f = 0.0f;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    float step = 0.0f;
    Color4 color{1.0f, 1.0f, 1.0f, 1.0f};
    std::vector<std::string> options;
    std::string s;
    std::string unit;
    std::string help;
    bool chroma = false; // Color settings: cycle hue every frame while the module is enabled
};

// Shared, serialized layout for HUD widgets. x/y are offsets from the selected anchor.
struct HudTransform {
    int anchor = 0;          // 0 TL, 1 TC, 2 TR, 3 ML, 4 C, 5 MR, 6 BL, 7 BC, 8 BR
    float x = 24.0f;
    float y = 24.0f;
    float scale = 1.0f;      // 0.5 .. 2.5
    float opacity = 0.85f;   // background opacity 0 .. 1
    float radius = 8.0f;
    float borderWidth = 1.0f;
    bool chroma = false;
    bool textShadow = true;
    bool hiddenInEditor = false; // "Hide" in the HUD editor temporarily suppresses a widget
};

inline const char* anchorName(int anchor) {
    static const char* kNames[9] = {"Top Left", "Top Center", "Top Right", "Mid Left", "Center",
                                    "Mid Right", "Bottom Left", "Bottom Center", "Bottom Right"};
    return kNames[(anchor < 0 || anchor > 8) ? 0 : anchor];
}

class Module {
public:
    virtual ~Module() = default;

    virtual std::string id() const = 0;
    virtual std::string name() const = 0;
    virtual std::string description() const = 0;
    virtual Category category() const = 0;

    virtual bool isHudModule() const { return false; }
    // True when the module needs an engine signature (version-specific memory hook). Without it
    // the module stays in the catalog but does nothing and says so in the UI.
    virtual bool requiresEngine() const { return false; }
    // Human-readable reason shown in the ClickGUI when requiresEngine() is true.
    virtual const char* requirementLabel() const { return "Needs engine signature"; }
    // Called once after construction; modules declare their settings here.
    virtual void onRegister() {}
    // Called by the UI after a setting changed (used e.g. by colour-grade presets).
    virtual void onSettingChanged(const std::string& settingId) { (void)settingId; }
    // Modules with an on-demand action (Zoom, Screenshot, ...) expose it as a quick button.
    virtual bool hasAction() const { return false; }
    virtual void onAction() {}

    virtual void onEnable() {}
    virtual void onDisable() {}
    virtual void onTick(float dt) {}
    virtual void onRenderGL(int width, int height) {}

    // Configuration state (persisted by ModuleManager).
    bool enabled = false;
    bool keybindEnabled = false;
    int keyCode = 0;          // Android keycode, 0 = unbound
    bool touchButton = false; // show quick toggle in the in-game HUD
    HudTransform hud{};
    std::vector<Setting> settings;    // current values
    std::vector<Setting> defaults;    // snapshot after onRegister()

    // ---- setting builders (return reference for optional chaining) ----
    Setting& addBool(const std::string& id, const std::string& label, bool def);
    Setting& addFloat(const std::string& id, const std::string& label, float def, float minV, float maxV,
                      const std::string& unit = "", float step = 0.0f);
    Setting& addInt(const std::string& id, const std::string& label, int def, int minV, int maxV,
                    const std::string& unit = "");
    Setting& addColor(const std::string& id, const std::string& label, Color4 def);
    Setting& addEnum(const std::string& id, const std::string& label, int def, std::vector<std::string> options);
    Setting& addString(const std::string& id, const std::string& label, const std::string& def);

    // ---- setting accessors ----
    Setting* findSetting(const std::string& id);
    const Setting* findSetting(const std::string& id) const;
    bool getBool(const std::string& id, bool fallback = false) const;
    float getFloat(const std::string& id, float fallback = 0.0f) const;
    int getInt(const std::string& id, int fallback = 0) const;
    Color4 getColor(const std::string& id, Color4 fallback = {}) const;
    std::string getString(const std::string& id, const std::string& fallback = "") const;

    void setBool(const std::string& id, bool v);
    void setFloat(const std::string& id, float v);
    void setInt(const std::string& id, int v);
    void setColor(const std::string& id, Color4 v);
    void setString(const std::string& id, const std::string& v);
    void resetDefaults() { settings = defaults; }

protected:
    Setting& push(Setting s);
    // Convenience for modules that only work with an engine signature.
    template <typename T>
    static T* resolved(const char* signatureId) {
        return reinterpret_cast<T*>(resolveSignature(signatureId));
    }
    static void* resolveSignature(const char* signatureId);
};

// Base class for modules that need a version-matched engine signature. Without one they remain
// in the catalog, are marked "Needs engine signature" in the ClickGUI and never touch memory.
class EngineModule : public Module {
public:
    bool requiresEngine() const override { return true; }
};

} // namespace skynox
