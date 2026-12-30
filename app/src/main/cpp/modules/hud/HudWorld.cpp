#include "modules/hud/HudModule.hpp"
#include "modules/hud/HudModules.hpp"
#include "modules/ModuleManager.hpp"
#include "core/GameState.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace skynox {
namespace {

using namespace hud;

struct Waypoint {
    std::string name;
    float x = 0, y = 0, z = 0;
};

std::vector<Waypoint> parseWaypoints(const std::string& spec) {
    std::vector<Waypoint> out;
    std::stringstream ss(spec);
    std::string item;
    while (std::getline(ss, item, ';')) {
        if (item.empty()) continue;
        // name:x:y:z (name may contain spaces)
        size_t c3 = item.rfind(':');
        if (c3 == std::string::npos) continue;
        size_t c2 = item.rfind(':', c3 - 1);
        if (c2 == std::string::npos) continue;
        size_t c1 = item.rfind(':', c2 - 1);
        if (c1 == std::string::npos) continue;
        try {
            Waypoint w;
            w.name = item.substr(0, c1);
            w.x = std::stof(item.substr(c1 + 1, c2 - c1 - 1));
            w.y = std::stof(item.substr(c2 + 1, c3 - c2 - 1));
            w.z = std::stof(item.substr(c3 + 1));
            while (!w.name.empty() && w.name.front() == ' ') w.name.erase(w.name.begin());
            if (w.name.empty()) w.name = "WP";
            if (out.size() < 12) out.push_back(w);
        } catch (const std::exception&) {
            // Skip malformed entry.
        }
    }
    return out;
}

// Bearing in Minecraft convention: 0 = South (+Z), 90 = West (-X), 180 = North (-Z), 270 = East (+X).
float bearingDeg(float dx, float dz) {
    return atan2f(-dx, dz) * 57.2957795f;
}

// ---------------------------------------------------------------------------------------------
// Kill / Death Counter
// ---------------------------------------------------------------------------------------------
class KillDeath : public HudModule {
public:
    std::string id() const override { return "killdeath"; }
    std::string name() const override { return "Kill / Death Counter"; }
    std::string description() const override { return "Session kills, deaths and K/D ratio"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.killsValid.load(); }
    const char* waitingLabel() const override { return "K/D: needs game bridge"; }
    void onTick(float) override {
        int k = g_game.kills.load(), d = g_game.deaths.load();
        snprintf(buf_, sizeof(buf_), "K %d  D %d  K/D %.2f", k, d, d > 0 ? static_cast<float>(k) / static_cast<float>(d) : static_cast<float>(k));
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    char buf_[64] = "K 0  D 0  K/D 0.00";
};

// ---------------------------------------------------------------------------------------------
// TPS / Server Tick Estimate
// ---------------------------------------------------------------------------------------------
class TpsEstimate : public HudModule {
public:
    std::string id() const override { return "tpsestimate"; }
    std::string name() const override { return "TPS Estimate"; }
    std::string description() const override { return "Server tick rate estimated from packet intervals"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.tpsValid.load(); }
    const char* waitingLabel() const override { return "TPS: needs game bridge"; }
    void onTick(float) override {
        snprintf(buf_, sizeof(buf_), "TPS %.1f", g_game.tps.load());
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float tps = g_game.tps.load();
        text(dl, pos, buf_, boldPx(s), tps >= 18.5f ? paint.good : (tps >= 14.0f ? paint.warn : paint.bad), hud.textShadow, true);
    }
private:
    char buf_[48] = "TPS 20.0";
};

// ---------------------------------------------------------------------------------------------
// Packet / Bandwidth Counter
// ---------------------------------------------------------------------------------------------
class PacketCounter : public HudModule {
public:
    std::string id() const override { return "packetcounter"; }
    std::string name() const override { return "Packet Counter"; }
    std::string description() const override { return "Network throughput in/out in KB/s"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return g_game.packetValid.load(); }
    const char* waitingLabel() const override { return "Packets: needs game bridge"; }
    void onTick(float) override {
        snprintf(buf_, sizeof(buf_), "Net %.1f KB/s in  %.1f KB/s out", g_game.packetInKbps.load(), g_game.packetOutKbps.load());
    }
    ImVec2 measure(float s) override { return textSize(buf_, boldPx(s), true); }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, buf_, boldPx(s), paint.text, hud.textShadow, true);
    }
private:
    char buf_[96] = "Net 0.0 KB/s in  0.0 KB/s out";
};

// ---------------------------------------------------------------------------------------------
// Waypoint Badges
// ---------------------------------------------------------------------------------------------
class WaypointsHud : public HudModule {
public:
    std::string id() const override { return "waypoints"; }
    std::string name() const override { return "Waypoint Badges"; }
    std::string description() const override { return "On-screen distance badges for saved coordinates"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addString("list", "Waypoints (name:x:y:z;...)", "Home:0:64:0");
        addEnum("limit", "Show", 0, {"Nearest 3", "Nearest 6", "All"});
    }
    bool hasData() const override { return g_game.playerPosValid.load() && !parseWaypoints(getString("list")).empty(); }
    const char* waitingLabel() const override { return "Waypoints: needs player position"; }
    void onTick(float) override {
        rows_.clear();
        if (!g_game.playerPosValid.load()) return;
        auto list = parseWaypoints(getString("list"));
        float px = g_game.posX.load(), py = g_game.posY.load(), pz = g_game.posZ.load();
        struct Row { std::string text; float dist; };
        std::vector<Row> tmp;
        for (const auto& w : list) {
            float dx = w.x - px, dy = w.y - py, dz = w.z - pz;
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            char buf[128];
            snprintf(buf, sizeof(buf), "%s  %dm  (%.0f, %.0f, %.0f)", w.name.c_str(), static_cast<int>(d), w.x, w.y, w.z);
            tmp.push_back({buf, d});
        }
        std::sort(tmp.begin(), tmp.end(), [](const Row& a, const Row& b) { return a.dist < b.dist; });
        int limitMode = getInt("limit");
        size_t maxRows = limitMode == 0 ? 3 : (limitMode == 1 ? 6 : 12);
        for (size_t i = 0; i < tmp.size() && i < maxRows; ++i) rows_.push_back(tmp[i].text);
    }
    ImVec2 measure(float s) override {
        float w = 0.0f;
        for (const auto& r : rows_) w = std::max(w, textSize(r, fontPx(s)).x);
        return ImVec2(w, rows_.empty() ? 0.0f : rows_.size() * rowHeight(s) - 3.0f * s);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float y = pos.y;
        for (const auto& r : rows_) {
            float dot = 4.0f * s;
            dl->AddCircleFilled(ImVec2(pos.x + dot, y + fontPx(s) * 0.5f), dot, paint.accent2, 8);
            text(dl, ImVec2(pos.x + dot * 2.0f + 6.0f * s, y), r, fontPx(s), paint.text, hud.textShadow);
            y += rowHeight(s);
        }
    }
private:
    std::vector<std::string> rows_;
};

// ---------------------------------------------------------------------------------------------
// Minimap (lightweight radar: bearing ring, heading, waypoints)
// ---------------------------------------------------------------------------------------------
class Minimap : public HudModule {
public:
    std::string id() const override { return "minimap"; }
    std::string name() const override { return "Minimap"; }
    std::string description() const override { return "Circular radar with heading, cardinal markers and waypoints"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addFloat("size", "Radar Size", 132.0f, 90.0f, 220.0f, "px");
        addFloat("range", "Range", 64.0f, 16.0f, 256.0f, "blocks");
        addBool("show_cardinal", "Cardinal Markers", true);
        addBool("show_waypoints", "Waypoints", true);
        addString("list", "Waypoints (name:x:y:z;...)", "Home:0:64:0");
    }
    bool hasData() const override { return g_game.playerPosValid.load(); }
    const char* waitingLabel() const override { return "Minimap: needs player position"; }
    ImVec2 measure(float s) override {
        float d = getFloat("size", 132.0f) * s;
        return ImVec2(d, d);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        float d = getFloat("size", 132.0f) * s;
        float r = d * 0.5f;
        ImVec2 c(pos.x + r, pos.y + r);
        float range = std::max(4.0f, getFloat("range", 64.0f));
        float yaw = g_game.yaw.load();
        dl->AddCircleFilled(c, r, IM_COL32(10, 9, 18, 150), 48);
        dl->AddCircle(c, r, withAlpha(paint.accent, 0.85f), 48, 2.0f * s);
        dl->AddCircle(c, r * 0.5f, IM_COL32(255, 255, 255, 26), 40, 1.0f * s);
        dl->AddLine(ImVec2(c.x - r * 0.82f, c.y), ImVec2(c.x + r * 0.82f, c.y), IM_COL32(255, 255, 255, 22), 1.0f * s);
        dl->AddLine(ImVec2(c.x, c.y - r * 0.82f), ImVec2(c.x, c.y + r * 0.82f), IM_COL32(255, 255, 255, 22), 1.0f * s);

        // Cardinal markers placed by world bearing relative to the player's facing direction.
        if (getBool("show_cardinal")) {
            struct Card { const char* label; float bearing; };
            static const Card kCards[4] = {{"N", 180.0f}, {"E", 270.0f}, {"S", 0.0f}, {"W", 90.0f}};
            for (const auto& cd : kCards) {
                float rel = (cd.bearing - yaw) * 0.0174532925f;
                ImVec2 p(c.x + sinf(rel) * (r - 11.0f * s), c.y - cosf(rel) * (r - 11.0f * s));
                float px = boldPx(s) * 0.72f;
                ImVec2 ts = textSize(cd.label, px, true);
                text(dl, ImVec2(p.x - ts.x * 0.5f, p.y - ts.y * 0.5f), cd.label, px,
                     (cd.bearing == 180.0f) ? paint.accent : paint.dim, hud.textShadow, true);
            }
        }

        // Waypoint dots.
        if (getBool("show_waypoints") && g_game.playerPosValid.load()) {
            float px0 = g_game.posX.load(), pz0 = g_game.posZ.load();
            dl->PushClipRect(pos, ImVec2(pos.x + d, pos.y + d), true);
            for (const auto& w : parseWaypoints(getString("list"))) {
                float dx = w.x - px0, dz = w.z - pz0;
                float dist = sqrtf(dx * dx + dz * dz);
                float rel = (bearingDeg(dx, dz) - yaw) * 0.0174532925f;
                float rad = std::min(dist / range, 0.90f) * r;
                ImVec2 p(c.x + sinf(rel) * rad, c.y - cosf(rel) * rad);
                dl->AddCircleFilled(p, 4.0f * s, paint.accent2, 10);
                dl->AddCircle(p, 6.5f * s, withAlpha(paint.accent2, 0.5f), 10, 1.0f * s);
            }
            dl->PopClipRect();
        }

        // Player arrow at center points up (= forward).
        dl->AddTriangleFilled(ImVec2(c.x, c.y - 7.0f * s), ImVec2(c.x - 5.0f * s, c.y + 6.0f * s),
                              ImVec2(c.x + 5.0f * s, c.y + 6.0f * s), paint.text);
    }
};

// ---------------------------------------------------------------------------------------------
// Now Playing / Media HUD
// ---------------------------------------------------------------------------------------------
class NowPlaying : public HudModule {
public:
    std::string id() const override { return "nowplaying"; }
    std::string name() const override { return "Now Playing"; }
    std::string description() const override { return "Current media track title and artist"; }
    Category category() const override { return Category::HUD; }
    bool hasData() const override { return !gameGetText(GameText::MediaTitle).empty(); }
    const char* waitingLabel() const override { return "Media: nothing playing"; }
    void onTick(float) override {
        title_ = gameGetText(GameText::MediaTitle);
        artist_ = gameGetText(GameText::MediaArtist);
    }
    ImVec2 measure(float s) override {
        float w = std::max(textSize(title_, boldPx(s), true).x, textSize(artist_, fontPx(s) * 0.82f).x);
        return ImVec2(std::max(w, 120.0f * s), boldPx(s) + (artist_.empty() ? 0.0f : rowHeight(s) * 0.85f));
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, title_.empty() ? "Nothing playing" : title_, boldPx(s), paint.text, hud.textShadow, true);
        if (!artist_.empty()) {
            text(dl, ImVec2(pos.x, pos.y + boldPx(s) + 2.0f * s), artist_, fontPx(s) * 0.82f, paint.dim, hud.textShadow);
        }
    }
private:
    std::string title_, artist_;
};

// ---------------------------------------------------------------------------------------------
// Engine-gated HUD tuners (bossbar, scoreboard, actionbar, sound radar)
// ---------------------------------------------------------------------------------------------
class EngineHud : public HudModule {
public:
    bool requiresEngine() const override { return true; }
    bool hasData() const override { return false; }
    const char* waitingLabel() const override { return "Needs an engine signature for this game version"; }
    ImVec2 measure(float s) override {
        return textSize(waitingLabel(), fontPx(s), false);
    }
    void draw(ImDrawList* dl, ImVec2 pos, float s, const HudPaint& paint) override {
        text(dl, pos, waitingLabel(), fontPx(s), paint.dim, hud.textShadow);
    }
};

class BossbarTuner : public EngineHud {
public:
    std::string id() const override { return "bossbar"; }
    std::string name() const override { return "Bossbar Customizer"; }
    std::string description() const override { return "Reposition, scale and recolour vanilla boss health bars"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addFloat("scale", "Bar Scale", 1.0f, 0.5f, 2.0f, "x");
        addFloat("offset_y", "Vertical Offset", 0.0f, -200.0f, 200.0f, "px");
        addColor("color", "Tint", {1.0f, 0.28f, 0.6f, 1.0f});
    }
};

class ScoreboardTuner : public EngineHud {
public:
    std::string id() const override { return "scoreboard"; }
    std::string name() const override { return "Scoreboard Customizer"; }
    std::string description() const override { return "Move, scale, hide or tint the sidebar scoreboard"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("hide", "Hide Scoreboard", false);
        addFloat("scale", "Scale", 1.0f, 0.5f, 2.0f, "x");
        addFloat("offset_x", "X Offset", 0.0f, -300.0f, 300.0f, "px");
        addFloat("offset_y", "Y Offset", 0.0f, -300.0f, 300.0f, "px");
        addBool("hide_red_numbers", "Hide Red Numbers", true);
    }
};

class ActionbarTuner : public EngineHud {
public:
    std::string id() const override { return "actionbar"; }
    std::string name() const override { return "Actionbar / Title Tuner"; }
    std::string description() const override { return "Adjust vertical offset, scale and fade of actionbar and title popups"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addFloat("scale", "Scale", 1.0f, 0.5f, 2.0f, "x");
        addFloat("offset_y", "Vertical Offset", 0.0f, -150.0f, 150.0f, "px");
        addFloat("fade_seconds", "Fade Duration", 0.5f, 0.0f, 3.0f, "s");
    }
};

class SoundRadar : public EngineHud {
public:
    std::string id() const override { return "soundradar"; }
    std::string name() const override { return "Subtitles / Sound Radar"; }
    std::string description() const override { return "Directional indicators for footsteps, explosions and bow shots"; }
    Category category() const override { return Category::HUD; }
    void onRegister() override {
        addBool("footsteps", "Footsteps", true);
        addBool("explosions", "Explosions", true);
        addBool("bows", "Bow Shots", true);
        addFloat("range", "Radar Range", 32.0f, 8.0f, 96.0f, "blocks");
    }
};

} // namespace

void registerHudWorld(ModuleManager& m) {
    m.add(std::make_unique<KillDeath>());
    m.add(std::make_unique<TpsEstimate>());
    m.add(std::make_unique<PacketCounter>());
    m.add(std::make_unique<WaypointsHud>());
    m.add(std::make_unique<Minimap>());
    m.add(std::make_unique<NowPlaying>());
    m.add(std::make_unique<BossbarTuner>());
    m.add(std::make_unique<ScoreboardTuner>());
    m.add(std::make_unique<ActionbarTuner>());
    m.add(std::make_unique<SoundRadar>());
}

} // namespace skynox
