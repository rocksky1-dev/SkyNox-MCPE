#include "core/GameState.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace skynox {

RuntimeState g_rt;
GameData g_game;
std::atomic<bool> g_streamerMode{false};

namespace {
std::string readFileTrim(const char* path) {
    std::ifstream f(path);
    if (!f) return {};
    std::string s;
    std::getline(f, s);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

uint64_t readMeminfoKb(const char* key) {
    std::ifstream f("/proc/meminfo");
    std::string line;
    const size_t klen = strlen(key);
    while (std::getline(f, line)) {
        if (line.compare(0, klen, key) == 0) {
            std::istringstream is(line.substr(klen));
            uint64_t kb = 0;
            is >> kb;
            return kb;
        }
    }
    return 0;
}
} // namespace

void refreshDeviceStats() {
    // Battery percentage / temperature / charging state (sysfs, readable without permissions on
    // the vast majority of Android devices; gracefully stays -1 when unavailable).
    std::string cap = readFileTrim("/sys/class/power_supply/battery/capacity");
    if (cap.empty()) cap = readFileTrim("/sys/class/power_supply/bms/capacity");
    if (!cap.empty()) g_rt.batteryPct.store(atoi(cap.c_str()));

    std::string temp = readFileTrim("/sys/class/power_supply/battery/temp");
    if (!temp.empty()) g_rt.batteryTempDeciC.store(atoi(temp.c_str()));

    std::string status = readFileTrim("/sys/class/power_supply/battery/status");
    g_rt.charging.store(!status.empty() && status[0] == 'C');

    uint64_t availKb = readMeminfoKb("MemAvailable:");
    uint64_t totalKb = readMeminfoKb("MemTotal:");
    g_rt.memAvailableMb.store(availKb / 1024);
    g_rt.memTotalMb.store(totalKb / 1024);

    // Resident set size from /proc/self/statm (field 2 is resident pages).
    std::ifstream statm("/proc/self/statm");
    if (statm) {
        uint64_t size = 0, resident = 0;
        statm >> size >> resident;
        long pageKb = 4;
        g_rt.appRssMb.store(resident * static_cast<uint64_t>(pageKb) / 1024);
    }
}

std::string gameGetText(GameText field) {
    std::lock_guard<std::mutex> lock(g_game.textMutex);
    switch (field) {
        case GameText::Server: return g_game.serverAddress;
        case GameText::Biome: return g_game.biome;
        case GameText::TargetName: return g_game.targetName;
        case GameText::MediaTitle: return g_game.mediaTitle;
        case GameText::MediaArtist: return g_game.mediaArtist;
        case GameText::SprintState: return g_game.sprintState;
    }
    return {};
}

void gameSetText(GameText field, const std::string& value) {
    std::lock_guard<std::mutex> lock(g_game.textMutex);
    switch (field) {
        case GameText::Server: g_game.serverAddress = value; break;
        case GameText::Biome: g_game.biome = value; break;
        case GameText::TargetName: g_game.targetName = value; break;
        case GameText::MediaTitle: g_game.mediaTitle = value; break;
        case GameText::MediaArtist: g_game.mediaArtist = value; break;
        case GameText::SprintState: g_game.sprintState = value; break;
    }
}

} // namespace skynox
