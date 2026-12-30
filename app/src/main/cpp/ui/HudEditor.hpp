#pragma once

#include "imgui.h"
#include "modules/Module.hpp"

namespace skynox::ui {

// Renders HUD widgets outside ImGui windows (on draw lists) and implements the drag-and-drop HUD
// editor with grid snapping, magnetic center guides and the bottom inspector pill.
class HudEditor {
public:
    // Clears selection / drag state (called when the editor opens or closes).
    static void reset();

    // Dim layer + alignment grid + center axes + safe-area margins.
    static void renderEditorBackdrop(ImDrawList* dl, int width, int height);

    // Draws every enabled HUD module. `editor` enables drag handling and ghost rendering of
    // hidden widgets. `drawList` is usually the background list (behind the ClickGUI host window).
    static void renderHud(ImDrawList* dl, int width, int height, bool editor, float timeSeconds);

    // Bottom inspector pill with Scale / Opacity / Reset Pos / Hide / Done.
    static void drawChrome(int width, int height);

    static bool isDragging();
    static Module* selected();
};

// Input-thread entry point: returns true and queues a toggle when (x, y) hits a quick touch
// button bound by a module ("touch button" binder in the ClickGUI settings drawer).
bool hitTestQuickButton(float x, float y);

} // namespace skynox::ui
