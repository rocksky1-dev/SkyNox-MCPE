#include "modules/hud/HudModules.hpp"
#include "modules/ModuleRegistrars.hpp"

namespace skynox {

void registerHudModules(ModuleManager& manager) {
    registerHudCore(manager);
    registerHudPlayer(manager);
    registerHudWorld(manager);
}

} // namespace skynox
