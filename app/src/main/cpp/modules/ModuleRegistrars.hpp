#pragma once

namespace skynox {
class ModuleManager;
void registerVisualModules(ModuleManager& manager);
void registerHudModules(ModuleManager& manager);
void registerPerformanceModules(ModuleManager& manager);
void registerPvpModules(ModuleManager& manager);
void registerUtilityModules(ModuleManager& manager);
} // namespace skynox
