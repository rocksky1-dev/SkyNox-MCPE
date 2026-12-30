#include "modules/Module.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/ModuleRegistrars.hpp"

namespace skynox {
namespace {

// =============================================================================================
// PvP, movement and touch ergonomics. Every module in this category acts on Minecraft's own
// input / camera / audio systems, so each one is gated behind a version-matched engine signature
// (see assets/signatures/signatures.json). With no signature they stay visible in the catalog,
// persist their settings, and never touch memory.
// =============================================================================================

class ToggleSprint : public EngineModule {
public:
    std::string id() const override { return "togglesprint"; }
    std::string name() const override { return "Toggle Sprint"; }
    std::string description() const override { return "Keep sprinting automatically without holding the sprint control"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addBool("only_forward", "Only While Moving Forward", true);
        addBool("stop_on_use", "Stop While Using Item", true);
        addBool("stop_on_sneak", "Stop While Sneaking", false);
    }
};

class ToggleSneak : public EngineModule {
public:
    std::string id() const override { return "togglesneak"; }
    std::string name() const override { return "Toggle Sneak"; }
    std::string description() const override { return "Lock the sneak state for bridging and inventory sorting"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addEnum("mode", "Mode", 0, {"Toggle", "Hold", "Always"});
        addBool("release_in_inventory", "Release In Inventory", true);
    }
};

class TouchControlsEnhancer : public EngineModule {
public:
    std::string id() const override { return "touchcontrols"; }
    std::string name() const override { return "Touch Controls Enhancer"; }
    std::string description() const override { return "On-screen button alpha, haptic feedback and extra quick-action buttons"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addInt("button_alpha", "Button Alpha", 100, 20, 100, "%");
        addBool("haptics", "Haptic Feedback", true);
        addBool("quick_zoom", "Quick Button: Zoom", true);
        addBool("quick_freelook", "Quick Button: Freelook", false);
        addBool("quick_screenshot", "Quick Button: Screenshot", true);
        addBool("quick_gui", "Quick Button: ClickGUI", true);
    }
};

class SnapLook : public EngineModule {
public:
    std::string id() const override { return "snaplook"; }
    std::string name() const override { return "SnapLook"; }
    std::string description() const override { return "Instant rear-view snap: switches to look behind while held"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addEnum("mode", "Mode", 0, {"Hold Rear", "Toggle Rear", "Front Third Person"});
        addFloat("turn_speed", "Turn Speed", 1.0f, 0.2f, 3.0f, "x");
    }
};

class SensitivityFix : public EngineModule {
public:
    std::string id() const override { return "sensitivity"; }
    std::string name() const override { return "Sensitivity Fix / Curve"; }
    std::string description() const override { return "Fine-grained X/Y sensitivity multipliers and touch smoothing"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addFloat("x_scale", "X Sensitivity", 1.0f, 0.25f, 2.5f, "x");
        addFloat("y_scale", "Y Sensitivity", 1.0f, 0.25f, 2.5f, "x");
        addFloat("smoothing", "Touch Smoothing", 0.0f, 0.0f, 0.9f);
        addEnum("curve", "Response Curve", 0, {"Linear", "Dynamic", "Precision"});
    }
};

class AutoGG : public EngineModule {
public:
    std::string id() const override { return "autogg"; }
    std::string name() const override { return "Auto-GG"; }
    std::string description() const override { return "Sends a configurable message when a match-end phrase appears in chat"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addString("message", "Message", "gg");
        addString("trigger", "End Phrase", "won the game");
        addFloat("delay", "Send Delay", 0.6f, 0.0f, 5.0f, "s");
    }
};

class AutoGlhf : public EngineModule {
public:
    std::string id() const override { return "autoglhf"; }
    std::string name() const override { return "Auto-GLHF / Chat Macros"; }
    std::string description() const override { return "Quick-send hotbar buttons for server commands and custom chat lines"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addBool("auto_glhf", "Auto GLHF On Match Start", false);
        addString("commands", "Quick Commands (comma separated)", "/hub,/spawn,/l,gg,glhf");
        addInt("button_rows", "Quick Bar Rows", 1, 1, 3);
    }
};

class NoDelay : public EngineModule {
public:
    std::string id() const override { return "nodelay"; }
    std::string name() const override { return "No Delay / Input Buffering"; }
    std::string description() const override { return "Dispatch touch events immediately to trim frame-queue latency"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addBool("flush_touch", "Immediate Touch Dispatch", true);
        addInt("frame_skip", "Max Frame Skip", 0, 0, 3);
        addBool("reduce_motion", "Reduce Android Motion Sampling", false);
    }
};

class HitSounds : public EngineModule {
public:
    std::string id() const override { return "hitsounds"; }
    std::string name() const override { return "Hit Sounds"; }
    std::string description() const override { return "Crisp client-side hit feedback (pop, bell, click or off)"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addEnum("sound", "Sound", 0, {"Pop", "Bell", "Click", "Off"});
        addFloat("volume", "Volume", 0.8f, 0.0f, 1.0f);
        addFloat("pitch", "Pitch", 1.0f, 0.5f, 2.0f);
        addBool("crit_accent", "Accent On Critical Hits", true);
    }
};

class KillEffects : public EngineModule {
public:
    std::string id() const override { return "killeffects"; }
    std::string name() const override { return "Kill Effects (Client-Side)"; }
    std::string description() const override { return "Local lightning flash, particle burst or confetti when you get a kill"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addEnum("effect", "Effect", 0, {"Lightning Flash", "Particle Burst", "Confetti", "Off"});
        addColor("color", "Effect Color", {0.95f, 0.28f, 0.60f, 1.0f});
        addFloat("intensity", "Intensity", 0.8f, 0.1f, 1.5f);
    }
};

class SoundVolumeMixer : public EngineModule {
public:
    std::string id() const override { return "soundmixer"; }
    std::string name() const override { return "Sound Volume Mixer"; }
    std::string description() const override { return "Separate sliders for hits, footsteps, UI and ambient weather"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addInt("hits", "Hit Sounds", 100, 0, 100, "%");
        addInt("footsteps", "Footsteps", 100, 0, 100, "%");
        addInt("ui", "UI Clicks", 100, 0, 100, "%");
        addInt("portal", "Portals", 100, 0, 100, "%");
        addInt("weather", "Weather / Ambient", 100, 0, 100, "%");
        addBool("mute_own_step", "Mute Own Footsteps", false);
    }
};

class SlotNumbers : public EngineModule {
public:
    std::string id() const override { return "slotnumbers"; }
    std::string name() const override { return "Inventory / Hotbar Slot Numbers"; }
    std::string description() const override { return "Clean 1-9 numbers on hotbar and inventory slots"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addBool("hotbar", "Hotbar Numbers", true);
        addBool("inventory", "Inventory Numbers", false);
        addFloat("scale", "Scale", 1.0f, 0.6f, 1.8f);
    }
};

class ScrollWrap : public EngineModule {
public:
    std::string id() const override { return "scrollwrap"; }
    std::string name() const override { return "Scroll Wrap / Hotbar Lock"; }
    std::string description() const override { return "Prevent accidental hotbar scroll wrap or drops during combat"; }
    Category category() const override { return Category::PvP; }
    void onRegister() override {
        addBool("wrap", "Wrap Hotbar Scrolling", false);
        addBool("lock_drop", "Lock Item Drop", true);
        addBool("lock_offhand", "Lock Offhand Swap", false);
    }
};

} // namespace

void registerPvpModules(ModuleManager& m) {
    m.add(std::make_unique<ToggleSprint>());
    m.add(std::make_unique<ToggleSneak>());
    m.add(std::make_unique<TouchControlsEnhancer>());
    m.add(std::make_unique<SnapLook>());
    m.add(std::make_unique<SensitivityFix>());
    m.add(std::make_unique<AutoGG>());
    m.add(std::make_unique<AutoGlhf>());
    m.add(std::make_unique<NoDelay>());
    m.add(std::make_unique<HitSounds>());
    m.add(std::make_unique<KillEffects>());
    m.add(std::make_unique<SoundVolumeMixer>());
    m.add(std::make_unique<SlotNumbers>());
    m.add(std::make_unique<ScrollWrap>());
}

} // namespace skynox
