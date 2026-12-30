#pragma once

#include "imgui.h"
#include "modules/Module.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace skynox::ui {

// In-game ClickGUI rendered with Dear ImGui inside the game's own EGL surface.
// Sidebar: All / Visual / HUD / Performance / PvP / Utility / Profiles / Settings.
// Top bar: live search, HUD Editor button, Enabled Only toggle, Close.
// Content: responsive module card grid + settings drawer.
// Modal sub-panels opened by utility modules: Profiles (0), Settings (1), Calculator (2),
// Notes (3), Crash Log (4), Favorites (5).
class ClickGUI {
public:
    static ClickGUI& get();

    // Drops transient state (search, selection, open panel). Keeps favorites on disk.
    void reset();

    // Called when a utility module requests a panel (g_rt.uiRequestPanel).
    void requestPanel(int panelId);
    bool anyPanelOpen() const { return panel_ >= 0; }
    int activePanel() const { return panel_; }
    void closePanel() { panel_ = -1; }

    // Renders one frame. Caller guarantees ClickGUI is open.
    void draw(int width, int height);

    // Sidebar indices 0..7.
    enum Sidebar { SideAll = 0, SideVisual, SideHud, SidePerf, SidePvp, SideUtility, SideProfiles, SideSettings };

private:
    ClickGUI() = default;

    void drawSidebar(ImDrawList* dl, ImVec2 pos, ImVec2 size);
    void drawTopBar(ImDrawList* dl, ImVec2 pos, ImVec2 size);
    void drawGrid(ImDrawList* dl, ImVec2 pos, ImVec2 size);
    void drawDrawer(ImDrawList* dl, ImVec2 pos, ImVec2 size);
    void drawModuleCard(ImDrawList* dl, Module* m, ImVec2 a, ImVec2 b, bool favorite);
    void drawSettingWidget(Module* m, Setting& s, float width);
    void drawColorPicker(Module* m, Setting& s, float width);
    void toggleFavorite(const std::string& id);
    bool isFavorite(const std::string& id) const;
    void loadFavorites();
    void saveFavorites() const;

    // Modal sub-panels.
    void drawModal(int width, int height);
    void drawProfilesPanel(float w, float h);
    void drawSettingsPanel(float w, float h);
    void drawCalculatorPanel(float w, float h);
    void drawNotesPanel(float w, float h);
    void drawCrashLogPanel(float w, float h);
    void drawFavoritesPanel(float w, float h);

    void setStatus(const std::string& msg, bool error = false);
    bool statusActive();

    int sidebar_ = SideAll;
    int panel_ = -1;
    char search_[64] = {0};
    bool enabledOnly_ = false;
    Module* selected_ = nullptr;
    int selectedSettingIndex_ = -1;

    // Favorites
    std::vector<std::string> favorites_;
    bool favoritesLoaded_ = false;

    // Profiles panel
    char newProfileName_[48] = {0};
    char importPath_[192] = {0};
    char serverAddr_[96] = {0};
    int serverProfileIdx_ = 0;
    int confirmDeleteIdx_ = -1;
    int64_t confirmDeleteUntil_ = 0;

    // Settings panel
    bool confirmResetAll_ = false;
    int64_t confirmResetUntil_ = 0;

    // Calculator panel
    char calcExpr_[160] = {0};
    std::string calcOutput_;
    std::string calcPortal_;
    bool calcHasResult_ = false;
    bool calcError_ = false;

    // Notes panel
    char notesBuf_[2048] = {0};
    bool notesLoaded_ = false;

    // Crash log panel
    std::string crashText_;
    bool crashLoaded_ = false;
    int64_t crashLoadedAt_ = 0;

    // Keybind capture
    Module* bindingModule_ = nullptr;
    bool bindingTouch_ = false;

    // Colour picker HSV cache
    Module* pickerModule_ = nullptr;
    std::string pickerSetting_;
    float pickerHsv_[3] = {0, 0, 1};

    // Transient status line
    std::string statusMsg_;
    bool statusError_ = false;
    int64_t statusUntil_ = 0;
};

} // namespace skynox::ui
