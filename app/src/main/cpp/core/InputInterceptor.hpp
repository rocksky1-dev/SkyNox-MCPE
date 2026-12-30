#pragma once

#include <cstdint>
#include <vector>

namespace skynox {

// Input event forwarded from the Android input thread to the GL thread, where Dear ImGui
// consumes it once per frame.
struct UiEvent {
    enum class Type { MousePos, MouseButton, Key, Text };
    Type type = Type::MousePos;
    float x = 0.0f, y = 0.0f;
    int button = 0;          // MouseButton: 0 left
    bool down = false;       // MouseButton / Key
    int androidKey = 0;      // Key: Android KEYCODE_*
    int imguiKey = 0;        // Key: ImGuiKey_*
    unsigned int codepoint = 0; // Text: Unicode codepoint
};

// Intercepts Android input queue events before they reach Minecraft.
//  - ClickGUI / HUD Editor / modal panels open: every touch and key is consumed and forwarded to
//    ImGui (zero input leak into the game).
//  - UI closed: events pass straight through; touches on the floating SkyNox chip are consumed
//    to drag the chip or toggle the ClickGUI. CPS and keystroke statistics are derived from the
//    passing events without altering them.
class InputInterceptor {
public:
    static bool install();
    static void uninstall();
    static bool installed();

    // GL thread: moves queued input events to ImGui.
    static std::vector<UiEvent> drainUiEvents();
    // GL thread: called once per frame so click counters and held-key highlights expire.
    static void tick(int64_t nowMs);
    // GL thread: true while the chip should be interactive (game surface visible).
    static void resetTransientState();

    // ---- external host input path -------------------------------------------------------------
    // Used by the SkyNox preview host (GameHostActivity's GLSurfaceView) where touches arrive
    // through the normal View system instead of a NativeActivity AInputQueue. Routing mirrors
    // the AInputQueue path exactly: UI open -> ImGui, UI closed -> chip drag / quick buttons /
    // CPS statistics.
    // phase: 0 = down, 1 = move, 2 = up, 3 = cancel.
    static void postExternalPointer(float x, float y, int phase);
    // Android keycode + shift state; routed to ImGui, the keystroke HUD and module keybinds.
    static void postExternalKey(int androidKey, bool shift, bool down);
};

} // namespace skynox
