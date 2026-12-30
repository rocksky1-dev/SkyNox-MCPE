#include "modules/hud/HudModule.hpp"
#include "modules/ModuleRegistrars.hpp"
#include "modules/ModuleManager.hpp"
#include "core/GameState.hpp"

#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace skynox {
namespace {

using namespace hud;

void centredText(ImDrawList* dl, ImVec2 boxMin, float bw, float bh, const std::string& t, float px, ImU32 col,
                 bool bold = false, bool shadow = false) {
    ImVec2 ts = textSize(t, px, bold);
    text(dl, ImVec2(boxMin.x + (bw - ts.x) * 0.5f, boxMin.y + (bh - ts.y) * 0.5f), t, px, col, shadow, bold);
}

// ---------------------------------------------------------------------------------------------
// FPS Counter
// ---------------------------------------------------------------------------------------------
class FpsCounter : public HudModule {
public:
    std::string id() const override { return "fpscounter"; }
    std::string name() const override { return "FPS Counter"; }
    std::string description() const override { return "Live frames per second with optional average and minimum"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("show_avg", "Show Average", true);
        addBool("show_min", "Show Minimum", false);
    }
    void onTick(float) override {
        int fps = g_rt.fps.load();
        if (fps <= 0) fps = 0;
        avg_ = avg_ <= 0.0f ? static_cast<float>(fps) : avg_ * 0.95f + static_cast<float>(fps) * 0.05f;
        if (min_ < 0 || fps < min_) min_ = fps;
        char buf[128];
        if (getBool("show_min")) {
            snprintf(buf, sizeof(buf), "FPS %d  avg %.0f  min %d", fps, avg_, min_ < 0 ? fps : min_);
        } else if (getBool("show_avg")) {
            snprintf(buf, sizeof(buf), "FPS %d  avg %.0f", fps, avg_);
        } else {
            snprintf(buf, sizeof(buf), "FPS %d", fps);
        }
        textLine_ = buf;
    }
    ImVec2 measure(float s) override { return textSize(textLine_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        ImU32 col = g_rt.fps.load() >= 55 ? paint.good : (g_rt.fps.load() >= 30 ? paint.warn : paint.bad);
        text(dl, pos, "FPS", boldPx(s), col, hud.textShadow, true);
        float w = textSize("FPS", boldPx(s), true).x;
        std::string rest = textLine_.size() > 4 ? textLine_.substr(3) : "";
        text(dl, ImVec2(pos.x + w, pos.y), rest, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    float avg_ = 0.0f;
    int min_ = -1;
    std::string textLine_ = "FPS 0";
};

// ---------------------------------------------------------------------------------------------
// CPS Counter
// ---------------------------------------------------------------------------------------------
class CpsCounter : public HudModule {
public:
    std::string id() const override { return "cpscounter"; }
    std::string name() const override { return "CPS Counter"; }
    std::string description() const override { return "Taps per second with a live click bar"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("show_right", "Show Right / Interact", true);
        addBool("show_bar", "Click Bar", true);
    }
    void onTick(float) override {
        int l = g_rt.cpsLeft.load();
        int r = g_rt.cpsRight.load();
        if (getBool("show_right")) {
            snprintf(buf_, sizeof(buf_), "CPS %d | %d", l, r);
        } else {
            snprintf(buf_, sizeof(buf_), "CPS %d", l);
        }
    }
    ImVec2 measure(float s) override {
        ImVec2 ts = textSize(buf_, boldPx(s), true);
        if (getBool("show_bar")) ts.y += 6.0f * s;
        return ts;
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float w = text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
        if (getBool("show_bar")) {
            float barW = std::max(w, 80.0f * s);
            float frac = std::clamp(g_rt.cpsLeft.load() / 15.0f, 0.0f, 1.0f);
            ImVec2 a(pos.x, pos.y + boldPx(s) + 4.0f * s);
            ImVec2 b(a.x + barW, a.y + 3.0f * s);
            dl->AddRectFilled(a, b, paint.bar, 2.0f * s);
            dl->AddRectFilled(a, ImVec2(a.x + barW * frac, b.y), paint.accent, 2.0f * s);
        }
    }
private:
    char buf_[64] = "CPS 0 | 0";
};

// ---------------------------------------------------------------------------------------------
// Ping Display
// ---------------------------------------------------------------------------------------------
class PingDisplay : public HudModule {
public:
    std::string id() const override { return "pingdisplay"; }
    std::string name() const override { return "Ping Display"; }
    std::string description() const override { return "Round-trip latency to the current server"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.pingValid.load(); }
    const char* waitingLabel() const override { return "Ping: needs game bridge"; }
    ImVec2 measure(float s) override {
        snprintf(buf_, sizeof(buf_), "Ping %d ms", g_game.pingMs.load());
        return textSize(buf_, boldPx(s), true);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        int ms = g_game.pingMs.load();
        ImU32 col = ms < 80 ? paint.good : (ms < 160 ? paint.warn : paint.bad);
        text(dl, pos, buf_, boldPx(s), col, hud.textShadow, true);
    }
private:
    char buf_[48] = "";
};

// ---------------------------------------------------------------------------------------------
// Keystrokes (WASD, Space, LMB/RMB) with press fade
// ---------------------------------------------------------------------------------------------
class Keystrokes : public HudModule {
public:
    std::string id() const override { return "keystrokes"; }
    std::string name() const override { return "Keystrokes"; }
    std::string description() const override { return "WASD, jump and attack/use indicators lit by real input"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("show_mouse", "Show Attack / Use", true);
        addBool("show_space", "Show Jump", true);
        addFloat("key_size", "Key Size", 34.0f, 22.0f, 64.0f, "px");
    }
    void onTick(float dt) override {
        for (int i = 0; i < 8; ++i) {
            bool held = (g_rt.keyMask.load() & (1u << i)) != 0;
            target_[i] = held ? 1.0f : 0.0f;
            fade_[i] += (target_[i] - fade_[i]) * std::min(1.0f, dt * 22.0f);
        }
    }
    ImVec2 measure(float s) override {
        float k = getFloat("key_size", 34.0f) * s;
        float g = 5.0f * s;
        int rows = 1;
        rows += 1;                              // A S D
        if (getBool("show_mouse")) rows += 1;   // LMB RMB
        if (getBool("show_space")) rows += 1;   // Space
        float h = rows * k + (rows - 1) * g;
        return ImVec2(3.0f * k + 2.0f * g, h);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float k = getFloat("key_size", 34.0f) * s;
        float g = 5.0f * s;
        float fontPx = boldPx(s) * 0.82f;
        auto key = [&](int col, int row, int span, const char* label, int fadeIdx) {
            ImVec2 a(pos.x + col * (k + g), pos.y + row * (k + g));
            ImVec2 b(a.x + span * k + (span - 1) * g, a.y + k);
            float f = fadeIdx >= 0 ? fade_[fadeIdx] : 0.0f;
            ImU32 bg = IM_COL32(14, 12, 22, 165);
            bg = ImLerp(bg, withAlpha(paint.accent, 0.92f), f);
            dl->AddRectFilled(a, b, bg, 6.0f * s);
            dl->AddRect(a, b, ImLerp(IM_COL32(255, 255, 255, 28), paint.accent, f), 6.0f * s, 0, 1.2f * s);
            ImU32 tc = ImLerp(paint.text, IM_COL32(255, 255, 255, 255), f);
            centredText(dl, a, b.x - a.x, b.y - a.y, label, fontPx, tc, true, hud.textShadow);
        };
        key(1, 0, 1, "W", 0);
        key(0, 1, 1, "A", 1);
        key(1, 1, 1, "S", 2);
        key(2, 1, 1, "D", 3);
        int row = 2;
        if (getBool("show_mouse")) {
            key(0, row, 1, "LMB", 6);
            key(1, row, 2, "RMB", 7);
            ++row;
        }
        if (getBool("show_space")) {
            key(0, row, 3, "SPACE", 4);
        }
        (void)g;
        (void)paint;
    }
private:
    float fade_[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    float target_[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

// ---------------------------------------------------------------------------------------------
// Clock / Real-Time + session timer
// ---------------------------------------------------------------------------------------------
class ClockModule : public HudModule {
public:
    std::string id() const override { return "clock"; }
    std::string name() const override { return "Clock"; }
    std::string description() const override { return "Local time (12h/24h) and optional session timer"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("format24", "24-Hour Clock", false);
        addBool("show_session", "Session Timer", true);
    }
    void onTick(float) override {
        accumulator_ += 0.0f;
        now_++;
        if (now_ % 15 != 0) return; // refresh ~4 times per second (tick is per frame, cheap anyway)
        time_t t = time(nullptr);
        struct tm tmv {};
        localtime_r(&t, &tmv);
        char buf[64];
        if (getBool("format24")) strftime(buf, sizeof(buf), "%H:%M:%S", &tmv);
        else strftime(buf, sizeof(buf), "%I:%M:%S %p", &tmv);
        clockText_ = buf;
        int64_t start = g_rt.sessionStartMs.load();
        int secs = start > 0 ? static_cast<int>((nowMs() - start) / 1000) : 0;
        sessionText_ = "Session " + formatTime(secs);
    }
    ImVec2 measure(float s) override {
        float w = textSize(clockText_, boldPx(s), true).x;
        float h = boldPx(s);
        if (getBool("show_session")) {
            w = std::max(w, textSize(sessionText_, fontPx(s) * 0.82f).x);
            h += rowHeight(s) * 0.9f;
        }
        return ImVec2(w, h);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, clockText_, boldPx(s), paint.text, hud.textShadow, true);
        if (getBool("show_session")) {
            text(dl, ImVec2(pos.x, pos.y + boldPx(s) + 2.0f * s), sessionText_, fontPx(s) * 0.82f, paint.dim, hud.textShadow);
        }
    }
private:
    static int64_t nowMs() {
        struct timespec ts {};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
    }
    uint64_t now_ = 0;
    float accumulator_ = 0.0f;
    std::string clockText_ = "--:--:--";
    std::string sessionText_ = "Session 00:00";
};

// ---------------------------------------------------------------------------------------------
// RAM / Memory Usage
// ---------------------------------------------------------------------------------------------
class RamUsage : public HudModule {
public:
    std::string id() const override { return "ramusage"; }
    std::string name() const override { return "RAM Usage"; }
    std::string description() const override { return "System memory usage and SkyNox resident set size"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override { addBool("show_rss", "Show SkyNox RSS", true); }
    void onTick(float) override {
        uint64_t total = g_rt.memTotalMb.load();
        uint64_t avail = g_rt.memAvailableMb.load();
        uint64_t used = total > avail ? total - avail : 0;
        if (total > 0) {
            snprintf(buf_, sizeof(buf_), "RAM %.1f / %.1f GB", used / 1024.0, total / 1024.0);
        } else {
            snprintf(buf_, sizeof(buf_), "RAM n/a");
        }
        snprintf(sub_, sizeof(sub_), "SkyNox RSS %llu MB", static_cast<unsigned long long>(g_rt.appRssMb.load()));
    }
    ImVec2 measure(float s) override {
        float w = textSize(buf_, boldPx(s), true).x;
        float h = boldPx(s);
        if (getBool("show_rss")) {
            w = std::max(w, textSize(sub_, fontPx(s) * 0.82f).x);
            h += rowHeight(s) * 0.9f;
        }
        return ImVec2(w, h);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float w = text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
        uint64_t total = g_rt.memTotalMb.load();
        uint64_t avail = g_rt.memAvailableMb.load();
        float frac = total > 0 ? static_cast<float>(total - std::min(total, avail)) / static_cast<float>(total) : 0.0f;
        ImVec2 a(pos.x, pos.y + boldPx(s) + 3.0f * s);
        float barW = std::max(w, 120.0f * s);
        dl->AddRectFilled(a, ImVec2(a.x + barW, a.y + 3.0f * s), paint.bar, 2.0f * s);
        dl->AddRectFilled(a, ImVec2(a.x + barW * frac, a.y + 3.0f * s), frac > 0.85f ? paint.bad : paint.accent, 2.0f * s);
        if (getBool("show_rss")) {
            text(dl, ImVec2(pos.x, pos.y + boldPx(s) + 9.0f * s), sub_, fontPx(s) * 0.82f, paint.dim, hud.textShadow);
        }
    }
private:
    char buf_[96] = "RAM --";
    char sub_[96] = "";
};

// ---------------------------------------------------------------------------------------------
// Battery & Device Temperature
// ---------------------------------------------------------------------------------------------
class BatteryTemp : public HudModule {
public:
    std::string id() const override { return "batterytemp"; }
    std::string name() const override { return "Battery & Temperature"; }
    std::string description() const override { return "Battery percentage, charging state and battery temperature"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_rt.batteryPct.load() >= 0; }
    const char* waitingLabel() const override { return "Battery: sensor unavailable"; }
    void onTick(float) override {
        int pct = g_rt.batteryPct.load();
        int temp = g_rt.batteryTempDeciC.load();
        bool chg = g_rt.charging.load();
        if (temp > 0) {
            snprintf(buf_, sizeof(buf_), "Battery %d%%  %.1fC%s", pct, temp / 10.0f, chg ? "  CHG" : "");
        } else {
            snprintf(buf_, sizeof(buf_), "Battery %d%%%s", pct, chg ? "  CHG" : "");
        }
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        int temp = g_rt.batteryTempDeciC.load();
        ImU32 col = temp >= 430 ? paint.bad : (temp >= 380 ? paint.warn : paint.text);
        text(dl, pos, buf_, boldPx(s), col, hud.textShadow, true);
    }
private:
    char buf_[96] = "";
};

// ---------------------------------------------------------------------------------------------
// Watermark
// ---------------------------------------------------------------------------------------------
class Watermark : public HudModule {
public:
    std::string id() const override { return "watermark"; }
    std::string name() const override { return "Watermark"; }
    std::string description() const override { return "SkyNox badge with optional inline FPS and ping ticker"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("show_fps", "Show FPS Inline", true);
        addBool("show_ping", "Show Ping Inline", false);
    }
    void onTick(float) override {
        ticker_.clear();
        if (getBool("show_fps")) {
            ticker_ += "  |  " + std::to_string(g_rt.fps.load()) + " FPS";
        }
        if (getBool("show_ping")) {
            if (g_game.pingValid.load()) ticker_ += "  |  " + std::to_string(g_game.pingMs.load()) + " ms";
            else ticker_ += "  |  -- ms";
        }
    }
    ImVec2 measure(float s) override {
        float w = textSize("SkyNox", boldPx(s) * 1.15f, true).x + textSize(ticker_, fontPx(s) * 0.9f).x;
        return ImVec2(w, boldPx(s) * 1.15f);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        ImU32 brand = hud.chroma ? animatedAccent(paint, static_cast<float>(ImGui::GetTime())) : paint.accent;
        float w = text(dl, pos, "SkyNox", boldPx(s) * 1.15f, brand, hud.textShadow, true);
        text(dl, ImVec2(pos.x + w, pos.y + boldPx(s) * 0.12f), ticker_, fontPx(s) * 0.9f, paint.dim, hud.textShadow);
    }
private:
    std::string ticker_ = "  |  0 FPS";
};

} // namespace

void registerHudCore(ModuleManager& m) {
    m.add(std::make_unique<FpsCounter>());
    m.add(std::make_unique<CpsCounter>());
    m.add(std::make_unique<PingDisplay>());
    m.add(std::make_unique<Keystrokes>());
    m.add(std::make_unique<ClockModule>());
    m.add(std::make_unique<RamUsage>());
    m.add(std::make_unique<BatteryTemp>());
    m.add(std::make_unique<Watermark>());
}

} // namespace skynox
