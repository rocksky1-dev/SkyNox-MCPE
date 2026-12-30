#pragma once

#include <string>

// Internal JNI bridge helpers implemented in main.cpp. They attach to the JVM as needed and are
// safe to call from the GL thread.
namespace skynox::bridge {
void setWindowBrightness(float value); // -1.0 restores the system default
void copyToClipboard(const std::string& text);
void launchMinecraft();                // brings the installed Minecraft app to the foreground
bool launchMinecraftInProcess();       // attempts the in-process host activity
std::string minecraftVersionName();
std::string deviceSummary();
} // namespace skynox::bridge
