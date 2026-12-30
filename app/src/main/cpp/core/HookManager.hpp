#pragma once

#include <string>

namespace skynox {

// Thin wrapper around ShadowHook (ByteDance). When the prefab is present (normal Gradle build)
// inline hooks are installed with shadowhook_hook_sym_name / shadowhook_hook_sym_addr.
// If the header is unavailable (e.g. local unit compile) hooks fail gracefully and report false.
class HookManager {
public:
    static bool init(bool debuggable);
    static bool installSymbol(const char* libName, const char* symName, void* replacement, void** originalOut);
    static bool installAddress(void* address, void* replacement, void** originalOut);
    static bool remove(void* replacement);
    static void removeAll();
    static bool available();
    static int installedCount();
};

} // namespace skynox
