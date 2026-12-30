#pragma once

#include <android/asset_manager.h>

#include <cstdint>
#include <deque>
#include <string>

namespace skynox {

// Owns the Dear ImGui context, the OpenGL ES 3 backend and the SkyNox in-game interface.
// All methods except setAssetManager()/toast() must be called on the GL thread.
class ImGuiRenderer {
public:
    static ImGuiRenderer& get();

    // Called from JNI initCore with the Activity's AssetManager (used to load the Inter fonts).
    void setAssetManager(AAssetManager* manager);

    // Informs the renderer that the EGL surface size changed. Fonts are rebuilt when the size
    // class changes enough that the old rasterisation would be uncomfortable to read.
    void onSurfaceResized(int width, int height);

    // Renders HUD + chip + ClickGUI + HUD editor for the current frame. GL context must be current.
    void renderFrame(int width, int height, float dt);
    // Releases GL resources and the ImGui context. Safe to call multiple times.
    void shutdown();
    bool initialized() const { return initialized_; }

    // Queues a short-lived notification pill shown in-game (thread-safe).
    void toast(const std::string& message);

    // Translates an Android keycode into a short label such as "W", "Space" or "None".
    static std::string keyName(int keyCode);

private:
    ImGuiRenderer() = default;
    bool init(int width, int height);
    bool loadFonts(float basePx);
    void drawChip(int width, int height);
    void drawToasts(int width, int height);
    void applyUiEvents();

    AAssetManager* assets_ = nullptr;
    bool initialized_ = false;
    bool initFailed_ = false;
    int basePx_ = 0;
    int surfaceW_ = 0, surfaceH_ = 0;
    uint64_t frameIndex_ = 0;

    struct ToastMsg {
        std::string text;
        int64_t expireMs;
    };
    std::deque<ToastMsg> toasts_;
};

} // namespace skynox
