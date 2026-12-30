#include "core/PatternScanner.hpp"
#include "core/Logger.hpp"

#include <cstring>
#include <dlfcn.h>
#include <elf.h>
#include <fstream>
#include <link.h>
#include <mutex>
#include <nlohmann/json.hpp>
#include <unordered_map>

namespace skynox {
namespace {

struct ParsedPattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask; // 1 = compare, 0 = wildcard
    bool valid = false;
    bool hasWildcard = false;
};

std::mutex g_sigMutex;
std::unordered_map<std::string, Signature> g_signatures;
std::string g_sigSummary = "no signatures loaded";
bool g_sigLoaded = false;

ParsedPattern parsePattern(const std::string& text) {
    ParsedPattern out;
    const char* p = text.c_str();
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\n') ++p;
        if (!*p) break;
        if (p[0] == '?' && p[1] == '?') {
            out.bytes.push_back(0);
            out.mask.push_back(0);
            out.hasWildcard = true;
            p += 2;
        } else {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int hi = hex(p[0]);
            int lo = p[1] ? hex(p[1]) : -1;
            if (hi < 0 || lo < 0) return ParsedPattern{};
            out.bytes.push_back(static_cast<uint8_t>((hi << 4) | lo));
            out.mask.push_back(1);
            p += 2;
        }
    }
    out.valid = !out.bytes.empty();
    return out;
}

std::string baseNameOnly(const std::string& path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

struct ModuleInfo {
    uintptr_t base = 0;
    std::string path;
};

int phdrCallback(struct dl_phdr_info* info, size_t, void* data) {
    auto* target = static_cast<std::pair<const std::string*, ModuleInfo*>*>(data);
    if (!info->dlpi_name || !info->dlpi_name[0]) return 0;
    std::string name = baseNameOnly(info->dlpi_name);
    if (name == *target->first) {
        target->second->base = static_cast<uintptr_t>(info->dlpi_addr);
        target->second->path = info->dlpi_name;
        return 1;
    }
    return 0;
}

bool findModule(const std::string& moduleName, ModuleInfo* out) {
    std::pair<const std::string*, ModuleInfo*> data{&moduleName, out};
    dl_iterate_phdr(phdrCallback, &data);
    return out->base != 0;
}

} // namespace

void PatternScanner::loadSignatures(const std::string& jsonPath, int gameVersionCode) {
    std::lock_guard<std::mutex> lock(g_sigMutex);
    g_signatures.clear();
    g_sigLoaded = true;
    std::ifstream f(jsonPath);
    if (!f) {
        g_sigSummary = "signatures file missing: " + jsonPath;
        SX_LOGW("PatternScanner: %s", g_sigSummary.c_str());
        return;
    }
    try {
        nlohmann::json root;
        f >> root;
        int loaded = 0;
        int skipped = 0;
        auto ingest = [&](const nlohmann::json& group) {
            if (!group.is_object() || !group.contains("signatures")) return;
            for (auto it = group["signatures"].begin(); it != group["signatures"].end(); ++it) {
                const auto& v = it.value();
                Signature s;
                s.id = it.key();
                s.module = v.value("module", "libminecraftpe.so");
                s.pattern = v.value("pattern", "");
                s.offset = v.value("offset", static_cast<ptrdiff_t>(0));
                s.kind = v.value("kind", "addr");
                if (s.pattern.empty()) {
                    ++skipped;
                    continue;
                }
                g_signatures[s.id] = s;
                ++loaded;
            }
        };
        // Optional default group, plus exact version group: "versions": {"<versionCode>": {...}}
        if (root.contains("default")) ingest(root["default"]);
        if (root.contains("versions") && root["versions"].is_object()) {
            std::string key = std::to_string(gameVersionCode);
            if (root["versions"].contains(key)) {
                ingest(root["versions"][key]);
                g_sigSummary = "loaded " + std::to_string(loaded) + " signatures for version " + key +
                               " (" + std::to_string(skipped) + " skipped)";
            } else {
                g_sigSummary = "loaded " + std::to_string(loaded) +
                               " default/fallback signatures; no version-specific entries for " + key;
            }
        } else {
            g_sigSummary = "loaded " + std::to_string(loaded) + " signatures (" + std::to_string(skipped) + " skipped)";
        }
        SX_LOGI("PatternScanner: %s", g_sigSummary.c_str());
    } catch (const std::exception& e) {
        g_sigSummary = std::string("signature parse error: ") + e.what();
        SX_LOGE("PatternScanner: %s", g_sigSummary.c_str());
    }
}

void PatternScanner::clearSignatures() {
    std::lock_guard<std::mutex> lock(g_sigMutex);
    g_signatures.clear();
    g_sigLoaded = false;
}

bool PatternScanner::hasSignature(const std::string& id) {
    std::lock_guard<std::mutex> lock(g_sigMutex);
    return g_signatures.find(id) != g_signatures.end();
}

const Signature* PatternScanner::signature(const std::string& id) {
    std::lock_guard<std::mutex> lock(g_sigMutex);
    auto it = g_signatures.find(id);
    return it == g_signatures.end() ? nullptr : &it->second;
}

std::string PatternScanner::loadedSummary() {
    std::lock_guard<std::mutex> lock(g_sigMutex);
    return g_sigSummary;
}

size_t PatternScanner::moduleExecSize(const std::string& moduleName, uintptr_t* execStart) {
    ModuleInfo info;
    if (!findModule(moduleName, &info)) return 0;
    size_t total = 0;
    uintptr_t first = 0;
    // dl_iterate_phdr gives us headers only in the callback; re-walk using the in-memory ELF header.
    const auto* eh = reinterpret_cast<const ElfW(Ehdr)*>(info.base);
    if (!eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) return 0;
    const auto* ph = reinterpret_cast<const ElfW(Phdr)*>(info.base + eh->e_phoff);
    for (int i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_LOAD) continue;
        if ((ph[i].p_flags & PF_X) == 0) continue;
        uintptr_t start = info.base + ph[i].p_vaddr;
        if (!first || start < first) first = start;
        total += ph[i].p_memsz;
    }
    if (execStart) *execStart = first;
    return total;
}

void* PatternScanner::findPattern(const std::string& moduleName, const std::string& idaPattern,
                                  uintptr_t* outBase, size_t* outOffset) {
    ParsedPattern pat = parsePattern(idaPattern);
    if (!pat.valid) return nullptr;
    ModuleInfo info;
    if (!findModule(moduleName, &info)) return nullptr;
    const auto* eh = reinterpret_cast<const ElfW(Ehdr)*>(info.base);
    if (!eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) return nullptr;
    const auto* ph = reinterpret_cast<const ElfW(Phdr)*>(info.base + eh->e_phoff);
    const size_t n = pat.bytes.size();

    for (int i = 0; i < eh->e_phnum; ++i) {
        if (ph[i].p_type != PT_LOAD || (ph[i].p_flags & PF_X) == 0) continue;
        const uint8_t* start = reinterpret_cast<const uint8_t*>(info.base + ph[i].p_vaddr);
        size_t size = static_cast<size_t>(ph[i].p_memsz);
        if (size < n) continue;
        const uint8_t* end = start + (size - n);
        // First byte is always concrete (patterns never start with a wildcard in our registry).
        const uint8_t first = pat.bytes[0];
        const uint8_t* cur = start;
        while (cur <= end) {
            const void* hit = memchr(cur, first, static_cast<size_t>(end - cur + 1));
            if (!hit) break;
            const uint8_t* c = static_cast<const uint8_t*>(hit);
            bool ok = true;
            if (pat.hasWildcard) {
                for (size_t k = 1; k < n; ++k) {
                    if (pat.mask[k] && c[k] != pat.bytes[k]) { ok = false; break; }
                }
            } else {
                ok = memcmp(c, pat.bytes.data(), n) == 0;
            }
            if (ok) {
                if (outBase) *outBase = info.base;
                if (outOffset) *outOffset = static_cast<size_t>(c - reinterpret_cast<const uint8_t*>(info.base));
                return const_cast<uint8_t*>(c);
            }
            cur = c + 1;
        }
    }
    return nullptr;
}

std::vector<void*> PatternScanner::findAll(const std::string& moduleName, const std::string& idaPattern,
                                           size_t maxResults) {
    std::vector<void*> results;
    ParsedPattern pat = parsePattern(idaPattern);
    if (!pat.valid) return results;
    ModuleInfo info;
    if (!findModule(moduleName, &info)) return results;
    const auto* eh = reinterpret_cast<const ElfW(Ehdr)*>(info.base);
    if (!eh || memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) return results;
    const auto* ph = reinterpret_cast<const ElfW(Phdr)*>(info.base + eh->e_phoff);
    const size_t n = pat.bytes.size();
    for (int i = 0; i < eh->e_phnum && results.size() < maxResults; ++i) {
        if (ph[i].p_type != PT_LOAD || (ph[i].p_flags & PF_X) == 0) continue;
        const uint8_t* start = reinterpret_cast<const uint8_t*>(info.base + ph[i].p_vaddr);
        size_t size = static_cast<size_t>(ph[i].p_memsz);
        if (size < n) continue;
        const uint8_t* end = start + (size - n);
        const uint8_t* cur = start;
        while (cur <= end && results.size() < maxResults) {
            const void* hit = memchr(cur, pat.bytes[0], static_cast<size_t>(end - cur + 1));
            if (!hit) break;
            const uint8_t* c = static_cast<const uint8_t*>(hit);
            bool ok = true;
            for (size_t k = 1; k < n; ++k) {
                if (pat.mask[k] && c[k] != pat.bytes[k]) { ok = false; break; }
            }
            if (ok) results.push_back(const_cast<uint8_t*>(c));
            cur = c + 1;
        }
    }
    return results;
}

void* PatternScanner::resolve(const std::string& id) {
    Signature sig;
    {
        std::lock_guard<std::mutex> lock(g_sigMutex);
        auto it = g_signatures.find(id);
        if (it == g_signatures.end()) return nullptr;
        sig = it->second;
    }
    void* hit = findPattern(sig.module, sig.pattern);
    if (!hit) {
        SX_LOGW("PatternScanner: signature '%s' not found in %s", id.c_str(), sig.module.c_str());
        return nullptr;
    }
    return static_cast<uint8_t*>(hit) + sig.offset;
}

uintptr_t PatternScanner::moduleBase(const std::string& moduleName) {
    ModuleInfo info;
    return findModule(moduleName, &info) ? info.base : 0;
}

uintptr_t PatternScanner::readPointer(uintptr_t address) {
    return address ? *reinterpret_cast<const uintptr_t*>(address) : 0;
}
float PatternScanner::readFloat(uintptr_t address) {
    return address ? *reinterpret_cast<const float*>(address) : 0.0f;
}
int32_t PatternScanner::readInt(uintptr_t address) {
    return address ? *reinterpret_cast<const int32_t*>(address) : 0;
}
void PatternScanner::writeFloat(uintptr_t address, float value) {
    if (address) *reinterpret_cast<float*>(address) = value;
}
void PatternScanner::writeInt(uintptr_t address, int32_t value) {
    if (address) *reinterpret_cast<int32_t*>(address) = value;
}
void PatternScanner::writeByte(uintptr_t address, uint8_t value) {
    if (address) *reinterpret_cast<uint8_t*>(address) = value;
}

} // namespace skynox
