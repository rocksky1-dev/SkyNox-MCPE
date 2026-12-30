#include "graphics/ScreenshotCapture.hpp"
#include "core/Logger.hpp"

#include <GLES3/gl3.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace skynox {
namespace {

std::string g_outputDir;
std::mutex g_pathMutex;
std::string g_lastPath;
std::atomic<int> g_savedCount{0};
std::atomic<int> g_pending{0};
std::mutex g_waitMutex;
std::condition_variable g_waitCv;

void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1) mkdir(cur.c_str(), 0755);
    }
    mkdir(path.c_str(), 0755);
}

void appendU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void appendChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    appendU32(out, static_cast<uint32_t>(len));
    size_t typeStart = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0) out.insert(out.end(), data, data + len);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, out.data() + typeStart, static_cast<uInt>(4 + len));
    appendU32(out, static_cast<uint32_t>(crc));
}

bool writePng(const std::string& path, const std::vector<uint8_t>& rgba, int width, int height) {
    // Raw scanlines with filter byte 0 (None) per row.
    const size_t stride = static_cast<size_t>(width) * 4;
    std::vector<uint8_t> raw(static_cast<size_t>(height) * (stride + 1));
    for (int y = 0; y < height; ++y) {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * (stride + 1);
        dst[0] = 0;
        memcpy(dst + 1, rgba.data() + static_cast<size_t>(y) * stride, stride);
    }
    uLongf compBound = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> comp(compBound);
    if (compress2(comp.data(), &compBound, raw.data(), static_cast<uLong>(raw.size()), 6) != Z_OK) {
        SX_LOGE("Screenshot: zlib compression failed");
        return false;
    }
    comp.resize(compBound);

    std::vector<uint8_t> png;
    png.reserve(comp.size() + 128);
    static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), kSig, kSig + 8);

    std::vector<uint8_t> ihdr;
    appendU32(ihdr, static_cast<uint32_t>(width));
    appendU32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // colour type RGBA
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    appendChunk(png, "IHDR", ihdr.data(), ihdr.size());
    appendChunk(png, "IDAT", comp.data(), comp.size());
    appendChunk(png, "IEND", nullptr, 0);

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) {
        SX_LOGE("Screenshot: cannot open %s for writing", path.c_str());
        return false;
    }
    size_t written = fwrite(png.data(), 1, png.size(), f);
    fclose(f);
    if (written != png.size()) {
        SX_LOGE("Screenshot: short write (%zu of %zu bytes)", written, png.size());
        return false;
    }
    return true;
}

std::string timestampName(const std::string& prefix) {
    time_t t = time(nullptr);
    struct tm tmv {};
    localtime_r(&t, &tmv);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s_%04d%02d%02d_%02d%02d%02d.png",
             prefix.empty() ? "skynox" : prefix.c_str(),
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    // Avoid overwriting when two screenshots happen within the same second.
    static std::atomic<int> seq{0};
    std::string name(buf);
    int s = seq.fetch_add(1);
    if (s > 0) {
        size_t dot = name.rfind(".png");
        name.insert(dot, "_" + std::to_string(s));
    }
    return name;
}

} // namespace

void ScreenshotCapture::setOutputDir(const std::string& dir) {
    g_outputDir = dir;
    if (!dir.empty()) mkdirs(dir);
}

const std::string& ScreenshotCapture::outputDir() {
    return g_outputDir;
}

bool ScreenshotCapture::captureDefaultFramebuffer(int width, int height, int yFlipTop, const std::string& prefix) {
    if (width <= 0 || height <= 0) return false;
    if (g_outputDir.empty()) {
        SX_LOGW("Screenshot: output directory not configured");
        return false;
    }
    mkdirs(g_outputDir);
    // Read tightly packed RGBA8 from the current read framebuffer.
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        SX_LOGE("Screenshot: glReadPixels failed (0x%04x)", err);
        return false;
    }
    if (yFlipTop) {
        const size_t stride = static_cast<size_t>(width) * 4;
        std::vector<uint8_t> row(stride);
        for (int y = 0; y < height / 2; ++y) {
            uint8_t* a = pixels.data() + static_cast<size_t>(y) * stride;
            uint8_t* b = pixels.data() + static_cast<size_t>(height - 1 - y) * stride;
            memcpy(row.data(), a, stride);
            memcpy(a, b, stride);
            memcpy(b, row.data(), stride);
        }
    }
    const std::string path = g_outputDir + "/" + timestampName(prefix);
    g_pending.fetch_add(1);
    std::thread worker([pixels = std::move(pixels), path, width, height]() {
        bool ok = writePng(path, pixels, width, height);
        if (ok) {
            {
                std::lock_guard<std::mutex> lock(g_pathMutex);
                g_lastPath = path;
            }
            g_savedCount.fetch_add(1);
            SX_LOGI("Screenshot saved: %s (%dx%d)", path.c_str(), width, height);
        }
        if (g_pending.fetch_sub(1) == 1) {
            std::lock_guard<std::mutex> lock(g_waitMutex);
            g_waitCv.notify_all();
        }
    });
    worker.detach();
    return true;
}

std::string ScreenshotCapture::lastSavedPath() {
    std::lock_guard<std::mutex> lock(g_pathMutex);
    return g_lastPath;
}

int ScreenshotCapture::savedCount() {
    return g_savedCount.load();
}

void ScreenshotCapture::waitPending() {
    std::unique_lock<std::mutex> lock(g_waitMutex);
    g_waitCv.wait(lock, [] { return g_pending.load() == 0; });
}

} // namespace skynox
