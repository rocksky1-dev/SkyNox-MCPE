#include "core/HookManager.hpp"
#include "core/Logger.hpp"

#include <mutex>
#include <unordered_map>

#if __has_include(<shadowhook.h>)
#define SKYNOX_HAVE_SHADOWHOOK 1
#include <shadowhook.h>
#endif

namespace skynox {
namespace {
std::mutex g_hookMutex;
std::unordered_map<void*, void*> g_stubs; // replacement -> shadowhook stub
bool g_hookInit = false;
bool g_hookAvailable = false;
} // namespace

bool HookManager::init(bool debuggable) {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    if (g_hookInit) return g_hookAvailable;
    g_hookInit = true;
#ifdef SKYNOX_HAVE_SHADOWHOOK
    int rc = shadowhook_init(SHADOWHOOK_MODE_UNIQUE, debuggable);
    g_hookAvailable = (rc == 0);
    if (!g_hookAvailable) {
        SX_LOGE("HookManager: shadowhook_init failed rc=%d", rc);
    } else {
        SX_LOGI("HookManager: shadowhook initialised (version %s)", shadowhook_get_version());
    }
#else
    g_hookAvailable = false;
    SX_LOGW("HookManager: built without shadowhook header; inline hooks disabled");
#endif
    return g_hookAvailable;
}

bool HookManager::available() {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    return g_hookAvailable;
}

bool HookManager::installSymbol(const char* libName, const char* symName, void* replacement, void** originalOut) {
    std::lock_guard<std::mutex> lock(g_hookMutex);
#ifdef SKYNOX_HAVE_SHADOWHOOK
    if (!g_hookAvailable) return false;
    void* stub = shadowhook_hook_sym_name(libName, symName, replacement, originalOut);
    if (!stub) {
        SX_LOGE("HookManager: hook %s!%s failed: %d", libName, symName, shadowhook_get_errno());
        return false;
    }
    g_stubs[replacement] = stub;
    SX_LOGI("HookManager: hooked %s!%s", libName, symName);
    return true;
#else
    (void)libName; (void)symName; (void)replacement; (void)originalOut;
    return false;
#endif
}

bool HookManager::installAddress(void* address, void* replacement, void** originalOut) {
    if (!address) return false;
    std::lock_guard<std::mutex> lock(g_hookMutex);
#ifdef SKYNOX_HAVE_SHADOWHOOK
    if (!g_hookAvailable) return false;
    void* stub = shadowhook_hook_sym_addr(address, replacement, originalOut);
    if (!stub) {
        SX_LOGE("HookManager: hook addr %p failed: %d", address, shadowhook_get_errno());
        return false;
    }
    g_stubs[replacement] = stub;
    SX_LOGI("HookManager: hooked address %p", address);
    return true;
#else
    (void)address; (void)replacement; (void)originalOut;
    return false;
#endif
}

bool HookManager::remove(void* replacement) {
    std::lock_guard<std::mutex> lock(g_hookMutex);
#ifdef SKYNOX_HAVE_SHADOWHOOK
    auto it = g_stubs.find(replacement);
    if (it == g_stubs.end()) return false;
    int rc = shadowhook_unhook(it->second);
    g_stubs.erase(it);
    return rc == 0;
#else
    (void)replacement;
    return false;
#endif
}

void HookManager::removeAll() {
    std::lock_guard<std::mutex> lock(g_hookMutex);
#ifdef SKYNOX_HAVE_SHADOWHOOK
    for (auto& kv : g_stubs) shadowhook_unhook(kv.second);
#endif
    g_stubs.clear();
}

int HookManager::installedCount() {
    std::lock_guard<std::mutex> lock(g_hookMutex);
    return static_cast<int>(g_stubs.size());
}

} // namespace skynox
