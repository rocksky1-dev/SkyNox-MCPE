#pragma once

#include <memory>
#include <string>
#include <vector>

namespace skynox {

// JSON profile store. Layout of <configDir>/profiles.json:
// {
//   "version": 1,
//   "active": "Default",
//   "profiles": { "<name>": <module-state-json> },
//   "perServer": { "<server address>": "<profile name>" }
// }
class ConfigManager {
public:
    static ConfigManager& get();

    bool init(const std::string& configDir);
    bool reload();
    bool save() const;
    const std::string& dir() const;

    std::vector<std::string> profileNames() const;
    bool hasProfile(const std::string& name) const;
    std::string profileJson(const std::string& name) const;
    void putProfile(const std::string& name, const std::string& moduleStateJson);
    bool deleteProfile(const std::string& name);
    std::string activeProfile() const;
    void setActiveProfile(const std::string& name);

    std::string perServerProfile(const std::string& server) const;
    void setPerServerProfile(const std::string& server, const std::string& profile);
    void clearPerServerProfile(const std::string& server);
    std::vector<std::pair<std::string, std::string>> perServerEntries() const;

    // Writes <configDir>/exports/<name>.json; returns the path or "" on failure.
    std::string exportProfile(const std::string& name) const;
    // Reads a profile JSON file and stores it under `name`; returns false on parse error.
    bool importProfile(const std::string& name, const std::string& path);

private:
    ConfigManager();
    ~ConfigManager();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skynox
