#pragma once

#include "imgui.h"

namespace skynox::icons {

enum class Icon {
    Grid,       // All modules
    Eye,        // Visual
    Layout,     // HUD
    Bolt,       // Performance
    Sword,      // PvP
    Wrench,     // Utility
    Layers,     // Profiles
    Gear,       // Settings / module settings
    Search,
    Close,
    Edit,       // Pencil / HUD editor
    Plus,
    Check,
    Trash,
    Reset,
    Play,
    Copy,
    Folder,
    Note,
    Calc,
    Logo,       // Crossed-nox diamond mark used by the chip
    Key,
    Touch,
    Image,
    Info,
    Target,
    Save,
    Import,
    Export,
    Power,
    ChevronDown,
    ChevronRight,
    Shield,
    Clock,
    Wifi,
};

// Vector icon drawn with ImDrawList primitives. `size` is the full square size in pixels.
void draw(ImDrawList* dl, Icon icon, ImVec2 center, float size, ImU32 col, float thickness = 0.0f);
// Icon for a module category index (-1 = All).
Icon forCategory(int categoryIndex);

} // namespace skynox::icons
