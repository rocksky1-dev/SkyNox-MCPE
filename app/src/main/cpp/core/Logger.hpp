#pragma once

#include <cstdarg>
#include <cstddef>
#include <string>

namespace skynox {

enum class LogLevel { Debug, Info, Warn, Error };

// Must be called once during core init. Creates <logDir>/skynox.log (appends).
void logInit(const std::string& logDir);
// Truncates and writes the active log file. Used by profile switches that want a fresh log.
void logRotate();
void logWrite(LogLevel level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
std::string logReadTail(size_t maxBytes = 24576);
std::string logFilePath();
std::string logDirPath();

} // namespace skynox

#define SX_LOGD(...) ::skynox::logWrite(::skynox::LogLevel::Debug, __VA_ARGS__)
#define SX_LOGI(...) ::skynox::logWrite(::skynox::LogLevel::Info, __VA_ARGS__)
#define SX_LOGW(...) ::skynox::logWrite(::skynox::LogLevel::Warn, __VA_ARGS__)
#define SX_LOGE(...) ::skynox::logWrite(::skynox::LogLevel::Error, __VA_ARGS__)
