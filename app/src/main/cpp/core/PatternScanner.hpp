#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace skynox {

struct Signature {
    std::string id;
    std::string module;   // e.g. "libminecraftpe.so"
    std::string pattern;  // IDA-style: "F0 48 2D E9 ?? ?? 4F F0"
    ptrdiff_t offset = 0; // offset added to the match address
    std::string kind;     // "addr" | "ptr" | "value"
};

// ELF64 AOB pattern scanner for loaded shared objects. Signatures are version-keyed and live in
// assets/signatures/signatures.json (copied to configDir on first launch). A missing signature is
// never fatal: callers get nullptr and log a warning.
class PatternScanner {
public:
    static void loadSignatures(const std::string& jsonPath, int gameVersionCode);
    static void clearSignatures();
    static bool hasSignature(const std::string& id);
    static const Signature* signature(const std::string& id);
    static std::string loadedSummary();

    static uintptr_t moduleBase(const std::string& moduleName);
    static size_t moduleExecSize(const std::string& moduleName, uintptr_t* execStart);

    // Returns the first match address inside the module's executable PT_LOAD segments.
    static void* findPattern(const std::string& moduleName, const std::string& idaPattern,
                             uintptr_t* outBase = nullptr, size_t* outOffset = nullptr);
    static std::vector<void*> findAll(const std::string& moduleName, const std::string& idaPattern,
                                      size_t maxResults = 32);

    // Resolves a loaded signature (pattern + offset) to an absolute address. nullptr when the
    // signature is unknown for this game version or the pattern is not found in memory.
    static void* resolve(const std::string& id);

    // Low-level helpers used once a signature resolved to a data pointer.
    static uintptr_t readPointer(uintptr_t address);
    static float readFloat(uintptr_t address);
    static int32_t readInt(uintptr_t address);
    static void writeFloat(uintptr_t address, float value);
    static void writeInt(uintptr_t address, int32_t value);
    static void writeByte(uintptr_t address, uint8_t value);
};

} // namespace skynox
