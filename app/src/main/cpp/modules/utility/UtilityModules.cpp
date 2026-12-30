#include "modules/Module.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/ModuleRegistrars.hpp"
#include "core/GameState.hpp"
#include "core/Logger.hpp"

#include <string>

namespace skynox {
namespace {

// Panel identifiers understood by the ClickGUI (g_rt.uiRequestPanel).
enum PanelId { kPanelProfiles = 0, kPanelSettings = 1, kPanelCalculator = 2, kPanelNotes = 3, kPanelCrashLog = 4, kPanelFavorites = 5 };

// ---------------------------------------------------------------------------------------------
// Chat Enhancer (needs the game's chat pipeline)
// ---------------------------------------------------------------------------------------------
class ChatEnhancer : public EngineModule {
public:
    std::string id() const override { return "chatenhancer"; }
    std::string name() const override { return "Chat Enhancer"; }
    std::string description() const override { return "Timestamps, tap-to-copy, duplicate stacking, opacity and compact spacing"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addBool("timestamps", "Timestamps", true);
        addBool("stack_duplicates", "Stack Duplicates (x3)", true);
        addBool("tap_to_copy", "Tap To Copy", true);
        addBool("compact", "Compact Spacing", false);
        addInt("opacity", "Background Opacity", 45, 0, 100, "%");
        addInt("line_limit", "Line Limit", 100, 20, 500, "lines");
        addBool("clear_button", "Show Clear Chat Button", true);
    }
};

// ---------------------------------------------------------------------------------------------
// Streamer / Privacy Mode
// ---------------------------------------------------------------------------------------------
class StreamerMode : public Module {
public:
    std::string id() const override { return "streamermode"; }
    std::string name() const override { return "Streamer / Privacy Mode"; }
    std::string description() const override { return "Hide gamertag, server IP, coordinates and friend names on screen"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addBool("hide_server", "Hide Server IP", true);
        addBool("hide_coords", "Hide Coordinates", true);
        addBool("hide_names", "Hide Player / Friend Names", true);
        addBool("hide_media", "Hide Now Playing", false);
        addBool("show_badge", "Show STREAMER Badge In Watermark", true);
    }
    void onTick(float) override { g_streamerMode.store(true); }
    void onDisable() override { g_streamerMode.store(false); }
};

// ---------------------------------------------------------------------------------------------
// Screenshot Capture
// ---------------------------------------------------------------------------------------------
class Screenshot : public Module {
public:
    std::string id() const override { return "screenshot"; }
    std::string name() const override { return "Screenshot Capture"; }
    std::string description() const override { return "Lossless PNG via glReadPixels saved to Pictures/SkyNox"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addBool("include_hud", "Include SkyNox Overlay", true);
        addString("prefix", "Filename Prefix", "skynox");
        addInt("delay_ms", "Delay", 0, 0, 2000, "ms");
    }
    bool hasAction() const override { return true; }
    void onAction() override {
        int delay = getInt("delay_ms", 0);
        if (delay <= 0) {
            g_rt.screenshotRequested.store(true);
        } else {
            pendingMs_ = delay;
        }
    }
    void onTick(float dt) override {
        if (pendingMs_ > 0) {
            pendingMs_ -= static_cast<int>(dt * 1000.0f);
            if (pendingMs_ <= 0) {
                pendingMs_ = 0;
                g_rt.screenshotRequested.store(true);
            }
        }
    }
    void onDisable() override { pendingMs_ = 0; }
private:
    int pendingMs_ = 0;
};

// ---------------------------------------------------------------------------------------------
// Profile / Config Manager (opens the in-game Profiles panel)
// ---------------------------------------------------------------------------------------------
class ProfileManager : public Module {
public:
    std::string id() const override { return "profiles"; }
    std::string name() const override { return "Profile / Config Manager"; }
    std::string description() const override { return "Save, load, duplicate, rename, import and export JSON profiles"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addBool("auto_save", "Auto Save On Change", true);
        addBool("confirm_delete", "Confirm Before Delete", true);
    }
    bool hasAction() const override { return true; }
    void onAction() override { g_rt.uiRequestPanel.store(kPanelProfiles); }
};

// ---------------------------------------------------------------------------------------------
// Per-Server Auto-Profiles
// ---------------------------------------------------------------------------------------------
class PerServerProfiles : public EngineModule {
public:
    std::string id() const override { return "perprofiles"; }
    std::string name() const override { return "Per-Server Auto-Profiles"; }
    std::string description() const override { return "Automatically switch profiles when joining a configured server address"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addBool("notify", "Show Switch Notice", true);
        addBool("only_once", "Apply Once Per Session", true);
    }
};

// ---------------------------------------------------------------------------------------------
// Server Pinger & Favorites (launcher pings; this panel edits the shared favorites list)
// ---------------------------------------------------------------------------------------------
class ServerPingerFavorites : public Module {
public:
    std::string id() const override { return "serverpinger"; }
    std::string name() const override { return "Server Pinger & Favorites"; }
    std::string description() const override { return "Manage favourite servers; live MOTD and ping are shown in the SkyNox launcher"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addString("favorites", "Favorites (name=address;...)", "The Hive=play.hivemc.com:19132;CubeCraft=play.cubecraft.net:19132");
        addInt("timeout_ms", "Ping Timeout", 1500, 300, 5000, "ms");
    }
    bool hasAction() const override { return true; }
    void onAction() override { g_rt.uiRequestPanel.store(kPanelFavorites); }
};

// ---------------------------------------------------------------------------------------------
// Crash Log Viewer (in-game panel; also available from the launcher Logs screen)
// ---------------------------------------------------------------------------------------------
class CrashLogViewer : public Module {
public:
    std::string id() const override { return "crashlog"; }
    std::string name() const override { return "Crash Log Viewer"; }
    std::string description() const override { return "Read the native log / tombstone and copy it for sharing"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override { addBool("wrap_long_lines", "Wrap Long Lines", true); }
    bool hasAction() const override { return true; }
    void onAction() override { g_rt.uiRequestPanel.store(kPanelCrashLog); }
};

// ---------------------------------------------------------------------------------------------
// Waypoints Manager (feeds the Waypoint HUD and Minimap)
// ---------------------------------------------------------------------------------------------
class WaypointsManager : public Module {
public:
    std::string id() const override { return "waypointmanager"; }
    std::string name() const override { return "Waypoints Manager"; }
    std::string description() const override { return "Central list of named waypoints shared with the Waypoint Badges HUD and Minimap"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override {
        addString("list", "Waypoints (name:x:y:z;...)", "Home:0:64:0;Portal:120:64:-80");
        addBool("auto_fill", "Auto-fill Home At First Move", false);
    }
    void onTick(float) override {
        auto& mm = ModuleManager::get();
        const std::string list = getString("list");
        // Keep both consumers in sync so there is a single source of truth while this module is on.
        if (Module* m = mm.find("waypoints")) {
            if (m != this && m->getString("list") != list) m->setString("list", list);
        }
        if (Module* m = mm.find("minimap")) {
            if (m->getString("list") != list) m->setString("list", list);
        }
    }
};

// ---------------------------------------------------------------------------------------------
// Calculator / Quick Notes
// ---------------------------------------------------------------------------------------------
class Calculator : public Module {
public:
    std::string id() const override { return "calculator"; }
    std::string name() const override { return "Calculator / Portal Math"; }
    std::string description() const override { return "Expression calculator plus Overworld/Nether coordinate pairing"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override { addBool("nether_ratio", "Show Nether 1:8 Ratio", true); }
    bool hasAction() const override { return true; }
    void onAction() override { g_rt.uiRequestPanel.store(kPanelCalculator); }
};

class QuickNotes : public Module {
public:
    std::string id() const override { return "notes"; }
    std::string name() const override { return "Quick Notes"; }
    std::string description() const override { return "Tiny translucent scratchpad for coordinates, prices and reminders"; }
    Category category() const override { return Category::Utility; }
    void onRegister() override { addString("text", "Note", ""); }
    bool hasAction() const override { return true; }
    void onAction() override { g_rt.uiRequestPanel.store(kPanelNotes); }
};

// ---------------------------------------------------------------------------------------------
// Discord Rich Presence Bridge
// ---------------------------------------------------------------------------------------------
class DiscordBridge : public Module {
public:
    std::string id() const override { return "discordrpc"; }
    std::string name() const override { return "Discord Rich Presence Bridge"; }
    std::string description() const override { return "Optional 'Playing on SkyNox Client' status through a Discord application bridge"; }
    Category category() const override { return Category::Utility; }
    const char* requirementLabel() const override { return "Needs Discord app bridge (not bundled)"; }
    void onRegister() override {
        addString("app_id", "Discord Application ID", "");
        addString("details", "Details", "Playing on SkyNox Client");
    }
};

} // namespace

void registerUtilityModules(ModuleManager& m) {
    m.add(std::make_unique<ChatEnhancer>());
    m.add(std::make_unique<StreamerMode>());
    m.add(std::make_unique<Screenshot>());
    m.add(std::make_unique<ProfileManager>());
    m.add(std::make_unique<PerServerProfiles>());
    m.add(std::make_unique<ServerPingerFavorites>());
    m.add(std::make_unique<CrashLogViewer>());
    m.add(std::make_unique<WaypointsManager>());
    m.add(std::make_unique<Calculator>());
    m.add(std::make_unique<QuickNotes>());
    m.add(std::make_unique<DiscordBridge>());
}

} // namespace skynox
