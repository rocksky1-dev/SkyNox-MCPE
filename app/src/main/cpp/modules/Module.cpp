#include "modules/Module.hpp"
#include "core/PatternScanner.hpp"

#include <algorithm>

namespace skynox {

void* Module::resolveSignature(const char* signatureId) {
    if (!signatureId) return nullptr;
    return PatternScanner::resolve(signatureId);
}

Setting& Module::push(Setting s) {
    settings.push_back(std::move(s));
    return settings.back();
}

Setting& Module::addBool(const std::string& id, const std::string& label, bool def) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::Bool;
    s.b = def;
    return push(std::move(s));
}

Setting& Module::addFloat(const std::string& id, const std::string& label, float def, float minV, float maxV,
                          const std::string& unit, float step) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::Float;
    s.f = std::clamp(def, minV, maxV);
    s.minVal = minV;
    s.maxVal = maxV;
    s.unit = unit;
    s.step = step;
    return push(std::move(s));
}

Setting& Module::addInt(const std::string& id, const std::string& label, int def, int minV, int maxV,
                        const std::string& unit) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::Int;
    s.i = std::clamp(def, minV, maxV);
    s.minVal = static_cast<float>(minV);
    s.maxVal = static_cast<float>(maxV);
    s.unit = unit;
    return push(std::move(s));
}

Setting& Module::addColor(const std::string& id, const std::string& label, Color4 def) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::Color;
    s.color = def;
    return push(std::move(s));
}

Setting& Module::addEnum(const std::string& id, const std::string& label, int def, std::vector<std::string> options) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::Enum;
    s.options = std::move(options);
    s.i = std::clamp(def, 0, s.options.empty() ? 0 : static_cast<int>(s.options.size()) - 1);
    return push(std::move(s));
}

Setting& Module::addString(const std::string& id, const std::string& label, const std::string& def) {
    Setting s;
    s.id = id;
    s.label = label;
    s.type = SettingType::String;
    s.s = def;
    return push(std::move(s));
}

Setting* Module::findSetting(const std::string& id) {
    for (auto& s : settings) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

const Setting* Module::findSetting(const std::string& id) const {
    for (const auto& s : settings) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

bool Module::getBool(const std::string& id, bool fallback) const {
    const Setting* s = findSetting(id);
    return s ? s->b : fallback;
}

float Module::getFloat(const std::string& id, float fallback) const {
    const Setting* s = findSetting(id);
    if (!s) return fallback;
    switch (s->type) {
        case SettingType::Float: return s->f;
        case SettingType::Int: return static_cast<float>(s->i);
        case SettingType::Bool: return s->b ? 1.0f : 0.0f;
        default: return fallback;
    }
}

int Module::getInt(const std::string& id, int fallback) const {
    const Setting* s = findSetting(id);
    if (!s) return fallback;
    switch (s->type) {
        case SettingType::Int: return s->i;
        case SettingType::Float: return static_cast<int>(s->f + 0.5f);
        case SettingType::Bool: return s->b ? 1 : 0;
        default: return fallback;
    }
}

Color4 Module::getColor(const std::string& id, Color4 fallback) const {
    const Setting* s = findSetting(id);
    return s ? s->color : fallback;
}

std::string Module::getString(const std::string& id, const std::string& fallback) const {
    const Setting* s = findSetting(id);
    return s ? s->s : fallback;
}

void Module::setBool(const std::string& id, bool v) {
    if (Setting* s = findSetting(id)) s->b = v;
}

void Module::setFloat(const std::string& id, float v) {
    if (Setting* s = findSetting(id)) s->f = std::clamp(v, s->minVal, s->maxVal);
}

void Module::setInt(const std::string& id, int v) {
    if (Setting* s = findSetting(id)) s->i = std::clamp(v, static_cast<int>(s->minVal), static_cast<int>(s->maxVal));
}

void Module::setColor(const std::string& id, Color4 v) {
    if (Setting* s = findSetting(id)) s->color = v;
}

void Module::setString(const std::string& id, const std::string& v) {
    if (Setting* s = findSetting(id)) s->s = v;
}

} // namespace skynox
