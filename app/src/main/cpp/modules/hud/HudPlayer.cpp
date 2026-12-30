#include "modules/hud/HudModule.hpp"
#include "modules/hud/HudModules.hpp"
#include "modules/ModuleManager.hpp"
#include "core/GameState.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace skynox {
namespace {

using namespace hud;

void centredText(ImDrawList* dl, ImVec2 boxMin, float bw, float bh, const std::string& t, float px, ImU32 col,
                 bool bold = false, bool shadow = false) {
    ImVec2 ts = textSize(t, px, bold);
    text(dl, ImVec2(boxMin.x + (bw - ts.x) * 0.5f, boxMin.y + (bh - ts.y) * 0.5f), t, px, col, shadow, bold);
}

// ---------------------------------------------------------------------------------------------
// Armor HUD
// ---------------------------------------------------------------------------------------------
class ArmorHud : public HudModule {
public:
    std::string id() const override { return "armorhud"; }
    std::string name() const override { return "Armor HUD"; }
    std::string description() const override { return "Durability bars for equipped armor and the held item"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override { addBool("show_hand", "Include Held Item", true); }
    bool hasData() const override { return g_game.armorValid.load(); }
    const char* waitingLabel() const override { return "Armor: needs game bridge"; }
    ImVec2 measure(float s) override {
        int n = getBool("show_hand") ? 5 : 4;
        float slot = 58.0f * s;
        return ImVec2(n * slot, 52.0f * s);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        static const char* kNames[5] = {"Helm", "Chest", "Legs", "Boots", "Hand"};
        int n = getBool("show_hand") ? 5 : 4;
        float slot = 58.0f * s;
        float small = fontPx(s) * 0.66f;
        for (int i = 0; i < n; ++i) {
            float x = pos.x + i * slot;
            float d = std::clamp(g_game.armorDurability[i], 0.0f, 1.0f);
            text(dl, ImVec2(x, pos.y), kNames[i], small, paint.dim, hud.textShadow);
            ImVec2 a(x, pos.y + small + 6.0f * s);
            ImVec2 b(x + slot - 10.0f * s, a.y + 6.0f * s);
            dl->AddRectFilled(a, b, paint.bar, 3.0f * s);
            ImU32 col = d > 0.5f ? paint.good : (d > 0.2f ? paint.warn : paint.bad);
            dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * d, b.y), col, 3.0f * s);
            char pct[16];
            snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(d * 100.0f + 0.5f));
            text(dl, ImVec2(x, b.y + 2.0f * s), pct, small, paint.text, hud.textShadow);
        }
    }
};

// ---------------------------------------------------------------------------------------------
// Status Effects HUD
// ---------------------------------------------------------------------------------------------
class StatusEffects : public HudModule {
public:
    std::string id() const override { return "statuseffects"; }
    std::string name() const override { return "Status Effects"; }
    std::string description() const override { return "Active potion effects with amplifier and countdown"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override { addBool("vertical", "Vertical Layout", true); }
    bool hasData() const override { return g_game.effectsValid.load(); }
    const char* waitingLabel() const override { return "Effects: needs game bridge"; }
    void onTick(float) override {
        std::lock_guard<std::mutex> lock(g_game.effectsMutex);
        rows_.clear();
        for (int i = 0; i < g_game.effectCount && i < 8; ++i) {
            const auto& e = g_game.effects[i];
            static const char* kRoman[5] = {"", "I", "II", "III", "IV"};
            int lv = std::clamp(e.level, 0, 4);
            char buf[96];
            int secs = static_cast<int>(e.seconds + 0.5f);
            snprintf(buf, sizeof(buf), "%s %s  %02d:%02d", e.name.c_str(), kRoman[lv], secs / 60, secs % 60);
            rows_.emplace_back(buf);
        }
    }
    ImVec2 measure(float s) override {
        if (rows_.empty()) return ImVec2(0, 0);
        if (!getBool("vertical")) {
            float w = 0.0f;
            for (const auto& r : rows_) w += textSize(r, fontPx(s)).x + 16.0f * s;
            return ImVec2(w - 16.0f * s, fontPx(s));
        }
        float w = 0.0f;
        for (const auto& r : rows_) w = std::max(w, textSize(r, fontPx(s)).x);
        return ImVec2(w, rows_.size() * rowHeight(s) - 3.0f * s);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float x = pos.x, y = pos.y;
        for (const auto& r : rows_) {
            if (getBool("vertical")) {
                float dot = 5.0f * s;
                dl->AddCircleFilled(ImVec2(x + dot, y + fontPx(s) * 0.5f), dot, paint.accent, 10);
                text(dl, ImVec2(x + dot * 2.0f + 6.0f * s, y), r, fontPx(s), paint.text, hud.textShadow);
                y += rowHeight(s);
            } else {
                float w = text(dl, ImVec2(x, y), r, fontPx(s), paint.text, hud.textShadow);
                x += w + 16.0f * s;
            }
        }
    }
private:
    std::vector<std::string> rows_;
};

// ---------------------------------------------------------------------------------------------
// Coordinates HUD
// ---------------------------------------------------------------------------------------------
class Coordinates : public HudModule {
public:
    std::string id() const override { return "coordinates"; }
    std::string name() const override { return "Coordinates"; }
    std::string description() const override { return "Player XYZ with optional Nether/Overworld ratio"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override { addBool("show_nether", "Show Nether / Overworld Ratio", false); }
    bool hasData() const override { return g_game.playerPosValid.load(); }
    const char* waitingLabel() const override { return "Coords: needs game bridge"; }
    void onTick(float) override {
        if (!g_game.playerPosValid.load() || g_streamerMode.load()) return;
        float x = g_game.posX.load(), y = g_game.posY.load(), z = g_game.posZ.load();
        snprintf(line_, sizeof(line_), "XYZ %.1f  %.1f  %.1f", x, y, z);
        snprintf(nether_, sizeof(nether_), "Nether  %.1f  %.1f", x / 8.0f, z / 8.0f);
    }
    ImVec2 measure(float s) override {
        if (g_streamerMode.load()) return textSize("XYZ hidden (Streamer Mode)", boldPx(s), true);
        float w = textSize(line_, boldPx(s), true).x;
        float h = boldPx(s);
        if (getBool("show_nether")) {
            w = std::max(w, textSize(nether_, fontPx(s)).x);
            h += rowHeight(s) * 0.9f;
        }
        return ImVec2(w, h);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        if (g_streamerMode.load() || !g_game.playerPosValid.load()) {
            text(dl, pos, "XYZ hidden (Streamer Mode)", boldPx(s), paint.dim, hud.textShadow, true);
            return;
        }
        text(dl, pos, line_, boldPx(s), paint.text, hud.textShadow, true);
        if (getBool("show_nether")) {
            text(dl, ImVec2(pos.x, pos.y + boldPx(s) + 2.0f * s), nether_, fontPx(s), paint.dim, hud.textShadow);
        }
    }
private:
    char line_[96] = "XYZ";
    char nether_[64] = "Nether";
};

// ---------------------------------------------------------------------------------------------
// Direction / Compass
// ---------------------------------------------------------------------------------------------
class DirectionHud : public HudModule {
public:
    std::string id() const override { return "directions"; }
    std::string name() const override { return "Direction / Compass"; }
    std::string description() const override { return "Facing cardinal, yaw angle and scrolling compass bar"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("compass_bar", "Compass Bar", true);
        addFloat("bar_width", "Bar Width", 260.0f, 140.0f, 520.0f, "px");
    }
    bool hasData() const override { return g_game.playerPosValid.load(); }
    const char* waitingLabel() const override { return "Compass: needs game bridge"; }
    void onTick(float) override {
        if (!g_game.playerPosValid.load()) return;
        yaw_ = g_game.yaw.load();
        float y = fmodf(yaw_, 360.0f);
        if (y < 0.0f) y += 360.0f;
        static const char* kCard[8] = {"S", "SW", "W", "NW", "N", "NE", "E", "SE"};
        int idx = static_cast<int>(std::floor(y / 45.0f + 0.5f)) & 7;
        snprintf(line_, sizeof(line_), "%s  %03.0f deg", kCard[idx], y);
    }
    ImVec2 measure(float s) override {
        float w = textSize(line_, boldPx(s), true).x;
        float h = boldPx(s);
        if (getBool("compass_bar")) {
            w = std::max(w, getFloat("bar_width", 260.0f) * s);
            h += 30.0f * s;
        }
        return ImVec2(w, h);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        if (!g_game.playerPosValid.load()) return;
        text(dl, pos, line_, boldPx(s), paint.text, hud.textShadow, true);
        if (!getBool("compass_bar")) return;
        float W = getFloat("bar_width", 260.0f) * s;
        float barH = 26.0f * s;
        ImVec2 a(pos.x, pos.y + boldPx(s) + 3.0f * s);
        ImVec2 b(a.x + W, a.y + barH);
        dl->AddRectFilled(a, b, IM_COL32(12, 10, 20, 110), 6.0f * s);
        dl->PushClipRect(a, b, true);
        float center = a.x + W * 0.5f;
        static const char* kLabels[8] = {"S", "SW", "W", "NW", "N", "NE", "E", "SE"};
        float yaw = fmodf(yaw_, 360.0f);
        if (yaw < 0.0f) yaw += 360.0f;
        for (int deg = 0; deg < 360; deg += 15) {
            float off = static_cast<float>(deg) - yaw;
            while (off > 180.0f) off -= 360.0f;
            while (off < -180.0f) off += 360.0f;
            if (fabsf(off) > 95.0f) continue;
            float x = center + off / 90.0f * (W * 0.5f);
            bool major = (deg % 45) == 0;
            float tickH = (major ? 9.0f : 5.0f) * s;
            dl->AddLine(ImVec2(x, a.y + 2.0f * s), ImVec2(x, a.y + 2.0f * s + tickH),
                        major ? paint.text : paint.dim, 1.5f * s);
            if (major) {
                const char* lbl = kLabels[deg / 45];
                float tw = textSize(lbl, boldPx(s) * 0.78f, true).x;
                text(dl, ImVec2(x - tw * 0.5f, a.y + 12.0f * s), lbl, boldPx(s) * 0.78f,
                     (deg == 0 || deg == 90 || deg == 180 || deg == 270) ? paint.accent : paint.text, hud.textShadow, true);
            }
        }
        // Center marker
        dl->AddTriangleFilled(ImVec2(center, a.y), ImVec2(center - 4.0f * s, a.y - 4.0f * s),
                              ImVec2(center + 4.0f * s, a.y - 4.0f * s), paint.accent);
        dl->AddLine(ImVec2(center, a.y + 2.0f * s), ImVec2(center, b.y - 2.0f * s), withAlpha(paint.accent, 0.7f), 1.5f * s);
        dl->PopClipRect();
    }
private:
    float yaw_ = 0.0f;
    char line_[64] = "S  000 deg";
};

// ---------------------------------------------------------------------------------------------
// Biome
// ---------------------------------------------------------------------------------------------
class BiomeDisplay : public HudModule {
public:
    std::string id() const override { return "biome"; }
    std::string name() const override { return "Biome Display"; }
    std::string description() const override { return "Name of the biome the player is standing in"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return !gameGetText(GameText::Biome).empty(); }
    const char* waitingLabel() const override { return "Biome: needs game bridge"; }
    void onTick(float) override {
        std::string b = gameGetText(GameText::Biome);
        line_ = b.empty() ? "Biome --" : ("Biome " + b);
    }
    ImVec2 measure(float s) override { return textSize(line_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, "Biome", boldPx(s), paint.accent, hud.textShadow, true);
        float w = textSize("Biome", boldPx(s), true).x;
        std::string rest = line_.size() > 5 ? line_.substr(5) : "";
        text(dl, ImVec2(pos.x + w, pos.y), rest, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    std::string line_ = "Biome --";
};

// ---------------------------------------------------------------------------------------------
// Speedometer
// ---------------------------------------------------------------------------------------------
class Speedometer : public HudModule {
public:
    std::string id() const override { return "speedometer"; }
    std::string name() const override { return "Speedometer"; }
    std::string description() const override { return "Player movement speed in blocks per second"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.speedValid.load(); }
    const char* waitingLabel() const override { return "Speed: needs game bridge"; }
    void onTick(float) override {
        snprintf(buf_, sizeof(buf_), "Speed %.2f b/s", g_game.speedBps.load());
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    char buf_[64] = "Speed 0.00 b/s";
};

// ---------------------------------------------------------------------------------------------
// Toggle Sprint / Sneak / Fly indicator
// ---------------------------------------------------------------------------------------------
class SprintIndicator : public HudModule {
public:
    std::string id() const override { return "sprintindicator"; }
    std::string name() const override { return "Sprint Indicator"; }
    std::string description() const override { return "Live movement state pill (sprinting, sneaking, flying)"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return !gameGetText(GameText::SprintState).empty(); }
    const char* waitingLabel() const override { return "State: needs game bridge"; }
    void onTick(float) override {
        std::string st = gameGetText(GameText::SprintState);
        text_ = st.empty() ? "[Idle]" : ("[" + st + "]");
    }
    ImVec2 measure(float s) override { return textSize(text_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, text_, boldPx(s), paint.accent, hud.textShadow, true);
    }
private:
    std::string text_ = "[Idle]";
};

// ---------------------------------------------------------------------------------------------
// Server / IP display
// ---------------------------------------------------------------------------------------------
class ServerDisplay : public HudModule {
public:
    std::string id() const override { return "serverdisplay"; }
    std::string name() const override { return "Server IP / Name"; }
    std::string description() const override { return "Address of the currently joined server (hidden in Streamer Mode)"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.serverValid.load(); }
    const char* waitingLabel() const override { return "Server: needs game bridge"; }
    void onTick(float) override {
        s_streamer = g_streamerMode.load();
        std::string srv = gameGetText(GameText::Server);
        line_ = s_streamer ? "Server hidden" : ("Server " + (srv.empty() ? "--" : srv));
    }
    ImVec2 measure(float s) override { return textSize(line_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, "Server", boldPx(s), paint.accent, hud.textShadow, true);
        float w = textSize("Server", boldPx(s), true).x;
        text(dl, ImVec2(pos.x + w, pos.y), line_.substr(6), boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    std::string line_ = "Server --";
    bool s_streamer = false;
};

// ---------------------------------------------------------------------------------------------
// Target HUD
// ---------------------------------------------------------------------------------------------
class TargetHud : public HudModule {
public:
    std::string id() const override { return "targethud"; }
    std::string name() const override { return "Target HUD"; }
    std::string description() const override { return "Card with last hit target name, health bar and distance"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.targetValid.load(); }
    const char* waitingLabel() const override { return "Target: needs game bridge"; }
    void onTick(float) override {
        name_ = gameGetText(GameText::TargetName);
        hp_ = g_game.targetHp.load();
        maxHp_ = std::max(1.0f, g_game.targetMaxHp.load());
        dist_ = g_game.targetDistance.load();
        char buf[64];
        snprintf(buf, sizeof(buf), "%.1f / %.0f HP  %.1f blocks", hp_, maxHp_, dist_);
        stats_ = buf;
    }
    ImVec2 measure(float s) override { return ImVec2(190.0f * s, 50.0f * s); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, name_.empty() ? "Target" : name_, boldPx(s), paint.text, hud.textShadow, true);
        float frac = std::clamp(hp_ / maxHp_, 0.0f, 1.0f);
        ImVec2 a(pos.x, pos.y + boldPx(s) + 4.0f * s);
        ImVec2 b(pos.x + 190.0f * s, a.y + 7.0f * s);
        dl->AddRectFilled(a, b, paint.bar, 3.5f * s);
        ImU32 col = frac > 0.5f ? paint.good : (frac > 0.25f ? paint.warn : paint.bad);
        dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * frac, b.y), col, 3.5f * s);
        text(dl, ImVec2(pos.x, b.y + 3.0f * s), stats_, fontPx(s) * 0.8f, paint.dim, hud.textShadow);
    }
private:
    std::string name_ = "Target";
    std::string stats_ = "0 / 20 HP";
    float hp_ = 0.0f, maxHp_ = 20.0f, dist_ = 0.0f;
};

// ---------------------------------------------------------------------------------------------
// Combo Counter
// ---------------------------------------------------------------------------------------------
class ComboCounter : public HudModule {
public:
    std::string id() const override { return "combocounter"; }
    std::string name() const override { return "Combo Counter"; }
    std::string description() const override { return "Consecutive hit combo tracker"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.comboValid.load(); }
    const char* waitingLabel() const override { return "Combo: needs game bridge"; }
    void onTick(float) override {
        snprintf(buf_, sizeof(buf_), "Combo x%d", g_game.combo.load());
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s) * 1.1f, true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        int c = g_game.combo.load();
        text(dl, pos, buf_, boldPx(s) * 1.1f, c >= 5 ? paint.accent : paint.text, hud.textShadow, true);
    }
private:
    char buf_[48] = "Combo x0";
};

// ---------------------------------------------------------------------------------------------
// Reach Display
// ---------------------------------------------------------------------------------------------
class ReachDisplay : public HudModule {
public:
    std::string id() const override { return "reachdisplay"; }
    std::string name() const override { return "Reach Display"; }
    std::string description() const override { return "Distance of the last successful melee hit"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.reachValid.load(); }
    const char* waitingLabel() const override { return "Reach: needs game bridge"; }
    void onTick(float) override {
        snprintf(buf_, sizeof(buf_), "Reach %.2f blocks", g_game.lastReach.load());
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    char buf_[64] = "Reach 0.00 blocks";
};

// ---------------------------------------------------------------------------------------------
// Item / Resource Counter
// ---------------------------------------------------------------------------------------------
class ItemCounter : public HudModule {
public:
    std::string id() const override { return "itemcounter"; }
    std::string name() const override { return "Item Counter"; }
    std::string description() const override { return "Tracked inventory counts (totems, arrows, apples, pearls, potions, blocks, cobwebs)"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return !rows_.empty(); }
    const char* waitingLabel() const override { return "Items: needs game bridge"; }
    void onTick(float) override {
        rows_.clear();
        auto add = [&](const char* label, int count) {
            if (count < 0) return;
            char buf[64];
            snprintf(buf, sizeof(buf), "%s  %d", label, count);
            rows_.emplace_back(buf);
        };
        add("Totems", g_game.countTotem.load());
        add("Arrows", g_game.countArrow.load());
        add("Golden Apples", g_game.countGapple.load());
        add("Ender Pearls", g_game.countPearl.load());
        add("Potions", g_game.countPotion.load());
        add("Blocks", g_game.countBlock.load());
        add("Cobwebs", g_game.countCobweb.load());
    }
    ImVec2 measure(float s) override {
        if (rows_.empty()) return ImVec2(0, 0);
        float w = 0.0f;
        for (const auto& r : rows_) w = std::max(w, textSize(r, fontPx(s)).x);
        return ImVec2(w, rows_.size() * rowHeight(s) - 3.0f * s);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float y = pos.y;
        for (const auto& r : rows_) {
            size_t sp = r.find("  ");
            std::string label = r.substr(0, sp);
            std::string value = sp == std::string::npos ? "" : r.substr(sp + 2);
            text(dl, ImVec2(pos.x, y), label, fontPx(s), paint.dim, hud.textShadow);
            float vw = textSize(value, fontPx(s), true).x;
            float right = pos.x + measure(s).x;
            text(dl, ImVec2(right - vw, y), value, fontPx(s), paint.text, hud.textShadow, true);
            y += rowHeight(s);
        }
    }
private:
    std::vector<std::string> rows_;
};

} // namespace

void registerHudPlayer(ModuleManager& m) {
    m.add(std::make_unique<ArmorHud>());
    m.add(std::make_unique<StatusEffects>());
    m.add(std::make_unique<Coordinates>());
    m.add(std::make_unique<DirectionHud>());
    m.add(std::make_unique<BiomeDisplay>());
    m.add(std::make_unique<Speedometer>());
    m.add(std::make_unique<SprintIndicator>());
    m.add(std::make_unique<ServerDisplay>());
    m.add(std::make_unique<TargetHud>());
    m.add(std::make_unique<ComboCounter>());
    m.add(std::make_unique<ReachDisplay>());
    m.add(std::make_unique<ItemCounter>());
}

} // namespace skynox
