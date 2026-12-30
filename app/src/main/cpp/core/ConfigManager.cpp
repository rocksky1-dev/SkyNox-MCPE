#include "core/ConfigManager.hpp"
#include "core/Logger.hpp"

#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sys/stat.h>

namespace skynox {
namespace {
void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) mkdir(cur.c_str(), 0755);
    }
    mkdir(path.c_str(), 0755);
}
} // namespace

struct ConfigManager::Impl {
    std::string dir;
    std::string path;
    nlohmann::json doc = nlohmann::json::object();

    void ensureShape() {
        if (!doc.is_object()) doc = nlohmann::json::object();
        if (!doc.contains("version")) doc["version"] = 1;
        if (!doc.contains("active") || !doc["active"].is_string()) doc["active"] = "Default";
        if (!doc.contains("profiles") || !doc["profiles"].is_object()) doc["profiles"] = nlohmann::json::object();
        if (!doc.contains("perServer") || !doc["perServer"].is_object()) doc["perServer"] = nlohmann::json::object();
    }
};

ConfigManager& ConfigManager::get() {
    static ConfigManager instance;
    return instance;
}

ConfigManager::ConfigManager() : impl_(std::make_unique<Impl>()) {}
ConfigManager::~ConfigManager() = default;

bool ConfigManager::init(const std::string& configDir) {
    impl_->dir = configDir;
    impl_->path = configDir + "/profiles.json";
    mkdirs(configDir);
    mkdirs(configDir + "/exports");
    return reload();
}

const std::string& ConfigManager::dir() const {
    return impl_->dir;
}

bool ConfigManager::reload() {
    impl_->doc = nlohmann::json::object();
    std::ifstream f(impl_->path);
    if (f) {
        try {
            f >> impl_->doc;
        } catch (const std::exception& e) {
            SX_LOGE("ConfigManager: profiles.json is corrupt (%s); starting with empty store", e.what());
            impl_->doc = nlohmann::json::object();
        }
    }
    impl_->ensureShape();
    return true;
}

bool ConfigManager::save() const {
    if (impl_->path.empty()) return false;
    impl_->ensureShape();
    std::string tmp = impl_->path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) {
            SX_LOGE("ConfigManager: cannot write %s", tmp.c_str());
            return false;
        }
        f << impl_->doc.dump(1);
        if (!f.good()) return false;
    }
    // Atomic replace so a crash mid-write never truncates the user's profiles.
    if (rename(tmp.c_str(), impl_->path.c_str()) != 0) {
        remove(impl_->path.c_str());
        if (rename(tmp.c_str(), impl_->path.c_str()) != 0) {
            SX_LOGE("ConfigManager: rename failed for %s", impl_->path.c_str());
            return false;
        }
    }
    return true;
}

std::vector<std::string> ConfigManager::profileNames() const {
    std::vector<std::string> out;
    for (auto it = impl_->doc["profiles"].begin(); it != impl_->doc["profiles"].end(); ++it) {
        out.push_back(it.key());
    }
    return out;
}

bool ConfigManager::hasProfile(const std::string& name) const {
    return impl_->doc["profiles"].contains(name);
}

std::string ConfigManager::profileJson(const std::string& name) const {
    if (!hasProfile(name)) return {};
    return impl_->doc["profiles"][name].dump();
}

void ConfigManager::putProfile(const std::string& name, const std::string& moduleStateJson) {
    if (name.empty()) return;
    try {
        impl_->doc["profiles"][name] = nlohmann::json::parse(moduleStateJson);
    } catch (const std::exception& e) {
        SX_LOGE("ConfigManager: profile '%s' JSON error: %s", name.c_str(), e.what());
    }
}

bool ConfigManager::deleteProfile(const std::string& name) {
    if (!hasProfile(name) || impl_->doc["profiles"].size() <= 1) return false;
    impl_->doc["profiles"].erase(name);
    if (impl_->doc["active"] == name) {
        impl_->doc["active"] = impl_->doc["profiles"].begin().key();
    }
    return true;
}

std::string ConfigManager::activeProfile() const {
    return impl_->doc.value("active", "Default");
}

void ConfigManager::setActiveProfile(const std::string& name) {
    impl_->doc["active"] = name;
}

std::string ConfigManager::perServerProfile(const std::string& server) const {
    if (server.empty() || !impl_->doc["perServer"].contains(server)) return {};
    return impl_->doc["perServer"][server].get<std::string>();
}

void ConfigManager::setPerServerProfile(const std::string& server, const std::string& profile) {
    if (server.empty()) return;
    impl_->doc["perServer"][server] = profile;
}

void ConfigManager::clearPerServerProfile(const std::string& server) {
    if (impl_->doc["perServer"].contains(server)) impl_->doc["perServer"].erase(server);
}

std::vector<std::pair<std::string, std::string>> ConfigManager::perServerEntries() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (auto it = impl_->doc["perServer"].begin(); it != impl_->doc["perServer"].end(); ++it) {
        out.emplace_back(it.key(), it.value().get<std::string>());
    }
    return out;
}

std::string ConfigManager::exportProfile(const std::string& name) const {
    if (!hasProfile(name)) return {};
    std::string outPath = impl_->dir + "/exports/" + name + ".json";
    std::ofstream f(outPath, std::ios::trunc);
    if (!f) return {};
    f << impl_->doc["profiles"][name].dump(2);
    return f.good() ? outPath : std::string();
}

bool ConfigManager::importProfile(const std::string& name, const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    try {
        nlohmann::json j;
        f >> j;
        impl_->doc["profiles"][name] = j;
        return true;
    } catch (const std::exception& e) {
        SX_LOGE("ConfigManager: import '%s' failed: %s", path.c_str(), e.what());
        return false;
    }
}

} // namespace skynox
