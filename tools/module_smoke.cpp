// SkyNox module smoke test (runs on any aarch64 Android/Linux host, e.g. Termux).
//
// Reproduces exactly what initCore() does on the GL-less path: logger init, config store init,
// registering all 101 modules, creating the default profiles, loading the "Default" profile and
// serializing state. A crash here reproduces the instant-crash-at-launch seen on device; a clean
// pass proves module registration/profile loading is not the cause.
//
// Build (Termux):
//   clang++ -std=c++20 -O1 -fexceptions -frtti \
//     tools/module_smoke.cpp core/*.cpp modules/*.cpp modules/hud/*.cpp modules/visual/*.cpp \
//     modules/performance/*.cpp modules/pvp/*.cpp modules/utility/*.cpp \
//     third_party/imgui/imgui*.cpp \
//     -I. -Ithird_party/imgui -I<stub-dir with GLES3/ + shadowhook.h> \
//     -o module_smoke -ldl -pthread
// Run: SKYNOX_SMOKE_DIR=/tmp/skynox_smoke ./module_smoke

#include "core/Logger.hpp"
#include "core/ConfigManager.hpp"
#include "core/GameState.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "modules/ModuleManager.hpp"

namespace skynox::bridge {
// Stub bridge: the real one calls back into Java; the smoke test has no JVM.
void setWindowBrightness(float) {}
void copyToClipboard(const std::string&) {}
void launchMinecraft() {}
bool launchMinecraftInProcess() { return false; }
std::string minecraftVersionName() { return "smoke-test-device"; }
std::string deviceSummary() { return "aarch64 smoke host"; }
} // namespace skynox::bridge

// Stub ShadowHook: HookManager must be constructible without the real library. Hooks are never
// installed during module registration, so these are never called in this test.
extern "C" {
int shadowhook_init(int, bool) { return -1; }
const char* shadowhook_get_version() { return "smoke-stub"; }
int shadowhook_get_errno() { return 0; }
void* shadowhook_hook_sym_name(const char*, const char*, void*, void**) { return nullptr; }
void* shadowhook_hook_sym_addr(void*, void*, void**) { return nullptr; }
int shadowhook_unhook(void*) { return -1; }
}

static void crashHandler(int sig) {
    fprintf(stderr, "\nSMOKE RESULT: CRASHED with signal %d during module init\n", sig);
    _exit(99);
}

int main() {
    signal(SIGSEGV, crashHandler);
    signal(SIGABRT, crashHandler);
    signal(SIGFPE, crashHandler);
    signal(SIGILL, crashHandler);

    const char* dirEnv = getenv("SKYNOX_SMOKE_DIR");
    std::string dir = dirEnv ? dirEnv : "/data/data/local/tmp/skynox_smoke";
    std::string cmd = "mkdir -p " + dir + "/config " + dir + "/logs";
    if (system(cmd.c_str()) != 0) {
        fprintf(stderr, "SMOKE RESULT: FAILED to create dirs under %s\n", dir.c_str());
        return 2;
    }

    using namespace skynox;
    logInit(dir + "/logs");
    SX_LOGI("smoke: logger ready");

    if (!ConfigManager::get().init(dir + "/config")) {
        fprintf(stderr, "SMOKE RESULT: FAILED ConfigManager init\n");
        return 3;
    }
    SX_LOGI("smoke: config store ready");

    auto& mm = ModuleManager::get();
    mm.init();
    SX_LOGI("smoke: %zu modules registered", mm.modules().size());

    mm.ensureDefaultProfiles();
    SX_LOGI("smoke: default profiles ensured");

    if (!mm.loadProfile("Default")) {
        fprintf(stderr, "SMOKE RESULT: FAILED loadProfile(Default)\n");
        return 4;
    }
    SX_LOGI("smoke: Default profile loaded, %d modules enabled", mm.enabledCount());

    const std::string state = mm.serializeState();
    printf("SMOKE RESULT: PASS (%zu modules, %d enabled, %zu byte state json)\n",
           mm.modules().size(), mm.enabledCount(), state.size());

    // Extra coverage: load every preset profile too.
    for (const auto& name : ModuleManager::presetNames()) {
        if (ConfigManager::get().hasProfile(name)) {
            if (!mm.loadProfile(name)) {
                printf("SMOKE RESULT: FAILED preset '%s'\n", name.c_str());
                return 5;
            }
            printf("  preset ok: %s\n", name.c_str());
        }
    }
    printf("SMOKE RESULT: ALL PASS\n");
    return 0;
}
