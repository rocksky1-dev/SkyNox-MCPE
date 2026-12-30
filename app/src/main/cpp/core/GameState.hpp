#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace skynox {

// Runtime statistics shared between hooks, modules and the HUD.
struct RuntimeState {
    std::atomic<int> fps{0};
    std::atomic<float> frameMs{16.7f};
    std::atomic<float> fps1Low{0.0f};
    std::atomic<int> cpsLeft{0};
    std::atomic<int> cpsRight{0};
    std::atomic<int> totalTouches{0};
    std::atomic<int> screenW{0};
    std::atomic<int> screenH{0};
    std::atomic<int> frameCount{0};

    // UI state (drives input routing and HUD visibility)
    std::atomic<bool> clickGuiOpen{false};
    std::atomic<bool> hudEditorOpen{false};
    std::atomic<bool> modalOpen{false};     // a ClickGUI sub-panel (profiles/settings/etc.) is showing
    std::atomic<bool> chipHovered{false};
    std::atomic<bool> uiCapturing{false};
    std::atomic<bool> keybindCapture{false}; // a module is waiting for the next key press
    std::atomic<bool> gameForeground{true};

    // Device stats (refreshed by DeviceStats::refresh() on the GL thread, once per second)
    std::atomic<int> batteryPct{-1};
    std::atomic<int> batteryTempDeciC{-1};
    std::atomic<bool> charging{false};
    std::atomic<uint64_t> memAvailableMb{0};
    std::atomic<uint64_t> memTotalMb{0};
    std::atomic<uint64_t> appRssMb{0};
    std::atomic<int> uiRequestPanel{-1}; // set by utility modules to open a ClickGUI panel (-1 = none)

    // Rendering knobs set by modules
    std::atomic<float> zoomFactor{1.0f};       // 1.0 = off
    std::atomic<float> screenAspectScale{1.0f}; // 1.0 = off
    std::atomic<int> fpsLimit{-1};              // <= 0 means unlimited

    // Floating chip geometry (framebuffer pixels), written by the renderer every frame and read
    // by the input hook to decide whether a touch starts on the chip.
    std::atomic<float> chipX{0.0f}, chipY{0.0f}, chipSize{0.0f};
    std::atomic<uint32_t> keyMask{0}; // bitmask of held keys/taps for the Keystrokes HUD

    // Screenshot request flag consumed on the GL thread.
    std::atomic<bool> screenshotRequested{false};

    // Timing
    std::atomic<int64_t> sessionStartMs{0};
};

// Game-derived data. Populated by the engine bridge when a version signature is resolved,
// or by Kotlin for platform-level facts. Every field has a validity flag so HUD modules can
// avoid showing invented numbers.
struct GameData {
    std::atomic<bool> engineHooked{false};
    std::atomic<bool> playerPosValid{false};
    std::atomic<float> posX{0.0f}, posY{0.0f}, posZ{0.0f};
    std::atomic<float> yaw{0.0f}, pitch{0.0f};

    std::atomic<bool> speedValid{false};
    std::atomic<float> speedBps{0.0f};

    std::atomic<bool> pingValid{false};
    std::atomic<int> pingMs{-1};

    std::atomic<bool> serverValid{false};
    std::mutex textMutex;
    std::string serverAddress;
    std::string biome;
    std::string targetName;
    std::string mediaTitle;
    std::string mediaArtist;
    std::string sprintState; // "", "Sprinting", "Sneaking", "Flying"

    std::atomic<bool> targetValid{false};
    std::atomic<float> targetHp{0.0f}, targetMaxHp{20.0f}, targetDistance{0.0f};

    std::atomic<bool> comboValid{false};
    std::atomic<int> combo{0};
    std::atomic<bool> reachValid{false};
    std::atomic<float> lastReach{0.0f};

    std::atomic<bool> killsValid{false};
    std::atomic<int> kills{0}, deaths{0};

    std::atomic<bool> tpsValid{false};
    std::atomic<float> tps{0.0f};
    std::atomic<bool> packetValid{false};
    std::atomic<float> packetInKbps{0.0f}, packetOutKbps{0.0f};

    // Armor durability 0..1 (index 0 helmet, 1 chest, 2 legs, 3 boots, 4 held item)
    std::atomic<bool> armorValid{false};
    float armorDurability[5] = {0, 0, 0, 0, 0};

    // Active status effects: name + remaining seconds (+ amplifier)
    std::atomic<bool> effectsValid{false};
    std::mutex effectsMutex;
    struct Effect { std::string name; float seconds; int level; };
    Effect effects[8];
    int effectCount = 0;

    // Tracked inventory item counts (-1 = unknown)
    std::atomic<int> countTotem{-1}, countArrow{-1}, countGapple{-1}, countPearl{-1}, countPotion{-1}, countBlock{-1}, countCobweb{-1};

    std::atomic<bool> waypointPlayerValid{false};
};

extern RuntimeState g_rt;
extern GameData g_game;
// Set by the Streamer Mode utility module every tick; HUD modules hide sensitive values while true.
extern std::atomic<bool> g_streamerMode;

// Reads /proc and sysfs. Cheap enough to call once per second.
void refreshDeviceStats();

enum class GameText { Server, Biome, TargetName, MediaTitle, MediaArtist, SprintState };
std::string gameGetText(GameText field);
void gameSetText(GameText field, const std::string& value);

} // namespace skynox
