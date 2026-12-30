#include "core/Logger.hpp"

#include <android/log.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace skynox {
namespace {
std::mutex g_logMutex;
std::string g_logDir;
std::string g_logFile;
int g_fd = -1;

const char* levelName(LogLevel l) {
    switch (l) {
        case LogLevel::Debug: return "D";
        case LogLevel::Info: return "I";
        case LogLevel::Warn: return "W";
        default: return "E";
    }
}

int levelPrio(LogLevel l) {
    switch (l) {
        case LogLevel::Debug: return ANDROID_LOG_DEBUG;
        case LogLevel::Info: return ANDROID_LOG_INFO;
        case LogLevel::Warn: return ANDROID_LOG_WARN;
        default: return ANDROID_LOG_ERROR;
    }
}

void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) {
            mkdir(cur.c_str(), 0755);
        }
    }
    mkdir(path.c_str(), 0755);
}

void writeAll(int fd, const char* data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, data + off, len - off);
        if (n <= 0) break;
        off += static_cast<size_t>(n);
    }
}
} // namespace

void logInit(const std::string& logDir) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_logDir = logDir;
    mkdirs(g_logDir);
    g_logFile = g_logDir + "/skynox.log";
    if (g_fd >= 0) close(g_fd);
    g_fd = open(g_logFile.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
}

void logRotate() {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_logFile.empty()) return;
    if (g_fd >= 0) close(g_fd);
    g_fd = open(g_logFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
}

void logWrite(LogLevel level, const char* fmt, ...) {
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    __android_log_print(levelPrio(level), "SkyNox", "%s", msg);

    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_fd < 0 || g_logFile.empty()) return;
    struct timespec ts {};
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tmv {};
    localtime_r(&ts.tv_sec, &tmv);
    char head[64];
    int hl = snprintf(head, sizeof(head), "%02d-%02d %02d:%02d:%02d.%03ld %s ",
                      tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec,
                      ts.tv_nsec / 1000000L, levelName(level));
    std::string line;
    line.reserve(hl + strlen(msg) + 2);
    line.append(head, static_cast<size_t>(hl));
    line.append(msg);
    line.push_back('\n');
    writeAll(g_fd, line.data(), line.size());
}

std::string logReadTail(size_t maxBytes) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    if (g_logFile.empty()) return {};
    FILE* f = fopen(g_logFile.c_str(), "rb");
    if (!f) return {};
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long start = size > static_cast<long>(maxBytes) ? size - static_cast<long>(maxBytes) : 0;
    fseek(f, start, SEEK_SET);
    std::string out(static_cast<size_t>(size - start), '\0');
    size_t rd = fread(out.data(), 1, out.size(), f);
    out.resize(rd);
    fclose(f);
    return out;
}

std::string logFilePath() {
    std::lock_guard<std::mutex> lock(g_logMutex);
    return g_logFile;
}

std::string logDirPath() {
    std::lock_guard<std::mutex> lock(g_logMutex);
    return g_logDir;
}

} // namespace skynox
