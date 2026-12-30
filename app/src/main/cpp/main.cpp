// SkyNox Client for MCPE - native entry point.
// JNI_OnLoad, JNI methods of com.rocksky.skynox.bridge.SkyNoxBridge, lifecycle, crash handler and
// the Kotlin-facing bridge helpers used by the C++ modules.

#include "core/Bridge.hpp"
#include "core/ConfigManager.hpp"
#include "core/GameState.hpp"
#include "core/HookManager.hpp"
#include "core/InputInterceptor.hpp"
#include "core/Logger.hpp"
#include "core/PatternScanner.hpp"
#include "graphics/EGLHook.hpp"
#include "graphics/ScreenshotCapture.hpp"
#include "graphics/ShaderPipeline.hpp"
#include "modules/ModuleManager.hpp"
#include "ui/ImGuiRenderer.hpp"

#include <jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unwind.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace {

constexpr const char* kTag = "SkyNox";

JavaVM* g_vm = nullptr;
jclass g_bridgeClass = nullptr; // global ref to com.rocksky.skynox.bridge.SkyNoxBridge
std::atomic<bool> g_coreReady{false};
std::mutex g_dirMutex;
std::string g_filesDir;
std::string g_configDir;
std::string g_logDir;
std::string g_picturesDir;
std::string g_mcVersion = "unknown";
std::string g_deviceSummary = "unknown device";

// ---- crash handler ---------------------------------------------------------------------------
std::atomic<bool> g_inCrash{false};
char g_crashLogPath[512] = {0};

struct BacktraceState {
    int fd;
    int depth;
    int maxDepth;
};

_Unwind_Reason_Code unwindCallback(_Unwind_Context* ctx, void* arg) {
    auto* st = static_cast<BacktraceState*>(arg);
    if (st->depth >= st->maxDepth) return _URC_END_OF_STACK;
    uintptr_t pc = _Unwind_GetIP(ctx);
    if (pc == 0) return _URC_END_OF_STACK;
    char line[96];
    int n = snprintf(line, sizeof(line), "  #%02d  0x%016lx\n", st->depth, static_cast<unsigned long>(pc));
    if (n > 0) {
        ssize_t ignored = write(st->fd, line, static_cast<size_t>(n));
        (void)ignored;
    }
    Dl_info info;
    if (dladdr(reinterpret_cast<void*>(pc), &info) && info.dli_fname) {
        int m = snprintf(line, sizeof(line), "         %s (+0x%lx)\n", info.dli_fname,
                         static_cast<unsigned long>(pc - reinterpret_cast<uintptr_t>(info.dli_fbase)));
        if (m > 0) {
            ssize_t ignored = write(st->fd, line, static_cast<size_t>(m));
            (void)ignored;
        }
    }
    st->depth++;
    return _URC_NO_REASON;
}

const char* signalName(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGABRT: return "SIGABRT";
        case SIGBUS: return "SIGBUS";
        case SIGILL: return "SIGILL";
        case SIGFPE: return "SIGFPE";
        default: return "SIGNAL";
    }
}

void writeCrashTombstone(int sig, siginfo_t* info, void* /*ucontext*/) {
    if (g_crashLogPath[0] == 0) return;
    int fd = open(g_crashLogPath, O_CREAT | O_WRONLY | O_APPEND, 0644);
    if (fd < 0) return;
    char header[512];
    time_t t = time(nullptr);
    struct tm tmv {};
    localtime_r(&t, &tmv);
    int n = snprintf(header, sizeof(header),
                     "\n==== SkyNox native crash ====\nTime: %04d-%02d-%02d %02d:%02d:%02d\nSignal: %d (%s)\nFault address: %p\n"
                     "Backtrace (program counters):\n",
                     tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec, sig, signalName(sig),
                     info ? info->si_addr : nullptr);
    if (n > 0) {
        ssize_t ignored = write(fd, header, static_cast<size_t>(n));
        (void)ignored;
    }
    BacktraceState st{fd, 0, 48};
    _Unwind_Backtrace(unwindCallback, &st);
    const char* footer = "==== end of tombstone ====\n";
    ssize_t ignored = write(fd, footer, strlen(footer));
    (void)ignored;
    close(fd);
}

void crashSignalHandler(int sig, siginfo_t* info, void* ucontext) {
    if (g_inCrash.exchange(true)) {
        // Crash inside the handler: let the process die immediately.
        signal(sig, SIG_DFL);
        raise(sig);
        _exit(139);
    }
    writeCrashTombstone(sig, info, ucontext);
    // Restore default action and re-raise so the fatal signal is reported normally.
    struct sigaction sa {};
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    sigaction(sig, &sa, nullptr);
    raise(sig);
}

void installCrashHandler() {
    if (g_logDir.empty()) return;
    snprintf(g_crashLogPath, sizeof(g_crashLogPath), "%s/native_crash.log", g_logDir.c_str());
    struct sigaction sa {};
    sa.sa_sigaction = crashSignalHandler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE}) sigaction(sig, &sa, nullptr);
}

// ---- JNI helpers -----------------------------------------------------------------------------
std::string jstr(JNIEnv* env, jstring s) {
    if (!s) return "";
    const char* utf = env->GetStringUTFChars(s, nullptr);
    if (!utf) return "";
    std::string out(utf);
    env->ReleaseStringUTFChars(s, utf);
    return out;
}

jstring toJstr(JNIEnv* env, const std::string& s) {
    return env->NewStringUTF(s.c_str());
}

JNIEnv* attachEnv(bool& attached) {
    attached = false;
    if (!g_vm) return nullptr;
    JNIEnv* env = nullptr;
    jint rc = g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (rc == JNI_OK) return env;
    if (rc == JNI_EDETACHED) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
        attached = true;
        return env;
    }
    return nullptr;
}

void detachIfNeeded(bool attached) {
    if (attached && g_vm) g_vm->DetachCurrentThread();
}

jclass bridgeClass(JNIEnv* env) {
    if (g_bridgeClass) return g_bridgeClass;
    jclass local = env->FindClass("com/rocksky/skynox/bridge/SkyNoxBridge");
    if (!local) return nullptr;
    g_bridgeClass = static_cast<jclass>(env->NewGlobalRef(local));
    env->DeleteLocalRef(local);
    return g_bridgeClass;
}

std::string callStaticString(const char* name, const char* sig) {
    bool attached = false;
    JNIEnv* env = attachEnv(attached);
    if (!env) return "";
    std::string out;
    jclass cls = bridgeClass(env);
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, name, sig);
        if (mid) {
            jstring res = static_cast<jstring>(env->CallStaticObjectMethod(cls, mid));
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            } else if (res) {
                out = jstr(env, res);
                env->DeleteLocalRef(res);
            }
        } else {
            env->ExceptionClear();
        }
    }
    detachIfNeeded(attached);
    return out;
}

void callStaticVoidString(const char* name, const std::string& value) {
    bool attached = false;
    JNIEnv* env = attachEnv(attached);
    if (!env) return;
    jclass cls = bridgeClass(env);
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, name, "(Ljava/lang/String;)V");
        if (mid) {
            jstring s = toJstr(env, value);
            env->CallStaticVoidMethod(cls, mid, s);
            env->DeleteLocalRef(s);
            if (env->ExceptionCheck()) env->ExceptionClear();
        } else {
            env->ExceptionClear();
        }
    }
    detachIfNeeded(attached);
}

bool ensureDir(const std::string& dir) {
    std::string cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && cur.size() > 1) mkdir(cur.c_str(), 0755);
    }
    return mkdir(dir.c_str(), 0755) == 0 || access(dir.c_str(), F_OK) == 0;
}

// Copies assets/signatures/signatures.json to configDir/signatures.json on first launch (or when
// the bundled registry is newer). Never fails hard: a missing file only means "no signatures".
void ensureSignaturesFile(JNIEnv* env, jobject assetManager) {
    std::string dest = g_configDir + "/signatures.json";
    if (access(dest.c_str(), F_OK) == 0) return;
    AAssetManager* mgr = AAssetManager_fromJava(env, assetManager);
    if (!mgr) return;
    AAsset* asset = AAssetManager_open(mgr, "signatures/signatures.json", AASSET_MODE_BUFFER);
    if (!asset) {
        SX_LOGW("Bundled signatures/signatures.json is missing from assets");
        return;
    }
    off_t len = AAsset_getLength(asset);
    std::string data(static_cast<size_t>(std::max<off_t>(len, 0)), '\0');
    int read = len > 0 ? AAsset_read(asset, data.data(), static_cast<size_t>(len)) : 0;
    AAsset_close(asset);
    if (read <= 0) return;
    data.resize(static_cast<size_t>(read));
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (out) out << data;
    SX_LOGI("Copied bundled signature registry to %s (%zu bytes)", dest.c_str(), data.size());
}

void refreshLabels() {
    std::string v = callStaticString("nativeMinecraftVersion", "()Ljava/lang/String;");
    if (!v.empty()) g_mcVersion = v;
    std::string d = callStaticString("nativeDeviceSummary", "()Ljava/lang/String;");
    if (!d.empty()) g_deviceSummary = d;
}

void saveOnExit() {
    if (!g_coreReady.load()) return;
    try {
        skynox::ModuleManager::get().saveActive();
        skynox::ConfigManager::get().save();
    } catch (...) {
    }
}

} // namespace

// ---- skynox::bridge (called by C++ modules) ---------------------------------------------------
namespace skynox::bridge {

void setWindowBrightness(float value) {
    bool attached = false;
    JNIEnv* env = attachEnv(attached);
    if (!env) return;
    jclass cls = bridgeClass(env);
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, "nativeBrightness", "(F)V");
        if (mid) {
            env->CallStaticVoidMethod(cls, mid, static_cast<jfloat>(value));
            if (env->ExceptionCheck()) env->ExceptionClear();
        } else {
            env->ExceptionClear();
        }
    }
    detachIfNeeded(attached);
}

void copyToClipboard(const std::string& text) {
    callStaticVoidString("nativeCopyToClipboard", text);
}

void launchMinecraft() {
    bool attached = false;
    JNIEnv* env = attachEnv(attached);
    if (!env) return;
    jclass cls = bridgeClass(env);
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, "nativeLaunchMinecraft", "()V");
        if (mid) {
            env->CallStaticVoidMethod(cls, mid);
            if (env->ExceptionCheck()) env->ExceptionClear();
        } else {
            env->ExceptionClear();
        }
    }
    detachIfNeeded(attached);
}

bool launchMinecraftInProcess() {
    bool attached = false;
    JNIEnv* env = attachEnv(attached);
    bool ok = false;
    if (!env) return false;
    jclass cls = bridgeClass(env);
    if (cls) {
        jmethodID mid = env->GetStaticMethodID(cls, "nativeLaunchInProcess", "()Z");
        if (mid) {
            ok = env->CallStaticBooleanMethod(cls, mid) == JNI_TRUE;
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                ok = false;
            }
        } else {
            env->ExceptionClear();
        }
    }
    detachIfNeeded(attached);
    return ok;
}

std::string minecraftVersionName() {
    return g_mcVersion;
}

std::string deviceSummary() {
    return g_deviceSummary;
}

} // namespace skynox::bridge

// ---- JNI_OnLoad -------------------------------------------------------------------------------
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_vm = vm;
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void*) {
    saveOnExit();
    g_vm = nullptr;
    (void)vm;
}

// ---- SkyNoxBridge native methods --------------------------------------------------------------
extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_initCore(JNIEnv* env, jclass, jstring filesDir, jobject assetManager,
                                                      jstring configDir, jstring logDir, jstring picturesDir,
                                                      jint mcVersionCode) {
    if (g_coreReady.load()) return JNI_TRUE;
    g_filesDir = jstr(env, filesDir);
    g_configDir = jstr(env, configDir);
    g_logDir = jstr(env, logDir);
    g_picturesDir = jstr(env, picturesDir);
    ensureDir(g_configDir);
    ensureDir(g_logDir);
    ensureDir(g_picturesDir);

    bridgeClass(env);
    skynox::logInit(g_logDir);
    SX_LOGI("==== SkyNox Client 1.0.0 (com.rocksky.skynox) starting ====");
    SX_LOGI("config=%s log=%s pictures=%s", g_configDir.c_str(), g_logDir.c_str(), g_picturesDir.c_str());
    installCrashHandler();
    refreshLabels();
    SX_LOGI("Minecraft: %s | Device: %s", g_mcVersion.c_str(), g_deviceSummary.c_str());

    ensureSignaturesFile(env, assetManager);
    skynox::PatternScanner::loadSignatures(g_configDir + "/signatures.json", static_cast<int>(mcVersionCode));

    if (!skynox::ConfigManager::get().init(g_configDir)) {
        SX_LOGE("ConfigManager failed to initialise; running with defaults");
    }
    auto& mm = skynox::ModuleManager::get();
    mm.init();
    mm.ensureDefaultProfiles();
    const std::string active = skynox::ConfigManager::get().activeProfile();
    if (!active.empty() && skynox::ConfigManager::get().hasProfile(active)) {
        mm.loadProfile(active);
    } else {
        mm.loadProfile("Default");
    }

    skynox::ScreenshotCapture::setOutputDir(g_picturesDir);
    skynox::ImGuiRenderer::get().setAssetManager(AAssetManager_fromJava(env, assetManager));
    skynox::refreshDeviceStats();
    g_coreReady.store(true);
    SX_LOGI("Core initialised: %d modules registered, %d enabled in profile '%s'", static_cast<int>(mm.modules().size()),
            mm.enabledCount(), skynox::ConfigManager::get().activeProfile().c_str());
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_installHooks(JNIEnv*, jclass) {
    if (!g_coreReady.load()) return JNI_FALSE;
    const bool egl = skynox::EGLHook::install();
    const bool input = skynox::InputInterceptor::install();
    SX_LOGI("installHooks: eglSwapBuffers=%s inputQueue=%s", egl ? "ok" : "failed", input ? "ok" : "failed");
    return (egl || input) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_isInitialized(JNIEnv*, jclass) {
    return g_coreReady.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_onSurfaceResized(JNIEnv*, jclass, jint width, jint height) {
    skynox::g_rt.screenW.store(width);
    skynox::g_rt.screenH.store(height);
    skynox::ImGuiRenderer::get().onSurfaceResized(width, height);
    skynox::EGLHook::resetFrameTiming();
    SX_LOGI("Surface resized: %dx%d", width, height);
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_setModuleEnabled(JNIEnv* env, jclass, jstring id, jboolean enabled) {
    if (!g_coreReady.load()) return JNI_FALSE;
    std::string moduleId = jstr(env, id);
    return skynox::ModuleManager::get().setEnabled(moduleId, enabled == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_captureScreenshot(JNIEnv*, jclass) {
    if (!g_coreReady.load() || !skynox::EGLHook::installed()) return JNI_FALSE;
    skynox::g_rt.screenshotRequested.store(true);
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_getStatsJson(JNIEnv* env, jclass) {
    using namespace skynox;
    nlohmann::json j;
    j["initialized"] = g_coreReady.load();
    j["fps"] = g_rt.fps.load();
    j["frameMs"] = g_rt.frameMs.load();
    j["fps1Low"] = g_rt.fps1Low.load();
    j["frames"] = g_rt.frameCount.load();
    j["screenW"] = g_rt.screenW.load();
    j["screenH"] = g_rt.screenH.load();
    j["modulesEnabled"] = ModuleManager::get().enabledCount();
    j["modulesTotal"] = static_cast<int>(ModuleManager::get().modules().size());
    j["engineHooked"] = g_game.engineHooked.load();
    j["hooksInstalled"] = HookManager::installedCount();
    j["hookManagerAvailable"] = HookManager::available();
    j["eglHooked"] = EGLHook::installed();
    j["inputHooked"] = InputInterceptor::installed();
    j["postFxReady"] = ShaderPipeline::get().ready();
    j["postFxFailed"] = ShaderPipeline::get().postFxFailed();
    j["screenshots"] = ScreenshotCapture::savedCount();
    j["lastScreenshot"] = ScreenshotCapture::lastSavedPath();
    j["clickGuiOpen"] = g_rt.clickGuiOpen.load();
    j["hudEditorOpen"] = g_rt.hudEditorOpen.load();
    j["signatures"] = PatternScanner::loadedSummary();
    j["mcVersion"] = g_mcVersion;
    j["device"] = g_deviceSummary;
    j["activeProfile"] = ConfigManager::get().activeProfile();
    j["batteryPct"] = g_rt.batteryPct.load();
    j["batteryTempDeciC"] = g_rt.batteryTempDeciC.load();
    j["memAvailableMb"] = static_cast<uint64_t>(g_rt.memAvailableMb.load());
    j["appRssMb"] = static_cast<uint64_t>(g_rt.appRssMb.load());
    return toJstr(env, j.dump());
}

JNIEXPORT jstring JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_getModulesJson(JNIEnv* env, jclass) {
    using namespace skynox;
    if (!g_coreReady.load()) return toJstr(env, "[]");
    auto& mm = ModuleManager::get();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& up : mm.modules()) {
        const Module* m = up.get();
        nlohmann::json o;
        o["id"] = m->id();
        o["name"] = m->name();
        o["description"] = m->description();
        o["category"] = categoryName(m->category());
        o["categoryIndex"] = static_cast<int>(m->category());
        o["enabled"] = m->enabled;
        o["engine"] = m->requiresEngine();
        o["ready"] = mm.engineReady(m);
        o["requirement"] = m->requiresEngine() ? m->requirementLabel() : "";
        o["hud"] = m->isHudModule();
        o["hasAction"] = m->hasAction();
        arr.push_back(o);
    }
    return toJstr(env, arr.dump());
}

JNIEXPORT jstring JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_getProfilesJson(JNIEnv* env, jclass) {
    using namespace skynox;
    nlohmann::json j;
    if (!g_coreReady.load()) return toJstr(env, "{}");
    auto& cfg = ConfigManager::get();
    j["active"] = cfg.activeProfile();
    j["names"] = cfg.profileNames();
    j["perServer"] = nlohmann::json::object();
    for (const auto& e : cfg.perServerEntries()) j["perServer"][e.first] = e.second;
    return toJstr(env, j.dump());
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_loadProfile(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return JNI_FALSE;
    return skynox::ModuleManager::get().loadProfile(jstr(env, name)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_createProfile(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return JNI_FALSE;
    std::string n = jstr(env, name);
    if (n.empty() || n == "Default" || skynox::ConfigManager::get().hasProfile(n)) return JNI_FALSE;
    skynox::ModuleManager::get().createProfile(n, skynox::ConfigManager::get().activeProfile());
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_saveProfileAs(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return JNI_FALSE;
    std::string n = jstr(env, name);
    if (n.empty()) return JNI_FALSE;
    skynox::ModuleManager::get().saveProfileAs(n);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_deleteProfile(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return JNI_FALSE;
    return skynox::ModuleManager::get().deleteProfile(jstr(env, name)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_saveActiveProfile(JNIEnv*, jclass) {
    if (!g_coreReady.load()) return;
    skynox::ModuleManager::get().saveActive();
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_applyPreset(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return;
    const std::string preset = jstr(env, name);
    auto& mm = skynox::ModuleManager::get();
    if (skynox::ConfigManager::get().hasProfile(preset)) {
        mm.loadProfile(preset);
    } else {
        SX_LOGW("applyPreset: unknown preset/profile '%s'", preset.c_str());
    }
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_clearPostFx(JNIEnv*, jclass) {
    if (!g_coreReady.load()) return;
    auto& mm = skynox::ModuleManager::get();
    for (const char* id : {"fullbright", "motionblur", "bloom", "colorgrading", "sharpen", "vignette", "chromaticaberration"}) {
        if (skynox::Module* m = mm.find(id)) mm.setEnabled(m, false, false);
    }
    mm.saveActive();
    SX_LOGI("Post-FX modules disabled (safe mode / user request)");
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_setToast(JNIEnv* env, jclass, jstring text) {
    skynox::ImGuiRenderer::get().toast(jstr(env, text));
}

JNIEXPORT jstring JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_getLogTail(JNIEnv* env, jclass, jint maxBytes) {
    size_t limit = static_cast<size_t>(std::clamp(static_cast<int>(maxBytes), 1024, 262144));
    std::string out;
    if (!g_logDir.empty()) {
        std::ifstream cf(g_logDir + "/native_crash.log", std::ios::binary);
        if (cf) {
            std::ostringstream ss;
            ss << cf.rdbuf();
            std::string native = ss.str();
            if (native.size() > limit / 2) native = native.substr(native.size() - limit / 2);
            if (!native.empty()) out += "== native_crash.log ==\n" + native + "\n\n";
        }
    }
    out += skynox::logReadTail(limit);
    return toJstr(env, out);
}

JNIEXPORT jstring JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_getPathsJson(JNIEnv* env, jclass) {
    nlohmann::json j;
    j["files"] = g_filesDir;
    j["config"] = g_configDir;
    j["logs"] = g_logDir;
    j["pictures"] = g_picturesDir;
    j["logFile"] = skynox::logFilePath();
    j["crashLog"] = g_logDir.empty() ? "" : (g_logDir + "/native_crash.log");
    return toJstr(env, j.dump());
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_applyRenderPreset(JNIEnv* env, jclass, jstring name) {
    if (!g_coreReady.load()) return;
    const std::string preset = jstr(env, name);
    auto& mm = skynox::ModuleManager::get();
    auto enable = [&](const char* id, bool on) {
        if (skynox::Module* m = mm.find(id)) mm.setEnabled(m, on, false);
    };
    auto setFloat = [&](const char* id, const char* key, float value) {
        skynox::Module* m = mm.find(id);
        if (!m) return;
        skynox::Setting* s = m->findSetting(key);
        if (!s || s->type != skynox::SettingType::Float) return;
        s->f = std::clamp(value, s->minVal, s->maxVal);
        m->onSettingChanged(key);
    };
    auto setEnum = [&](const char* id, const char* key, int index) {
        skynox::Module* m = mm.find(id);
        if (!m) return;
        skynox::Setting* s = m->findSetting(key);
        if (!s || s->type != skynox::SettingType::Enum) return;
        s->i = std::clamp(index, 0, static_cast<int>(s->options.size()) - 1);
        m->onSettingChanged(key);
    };

    if (preset == "Ultra") {
        enable("fpsboost", false);
        enable("maxfps", false);
        enable("thermalguard", false);
        enable("memorycleaner", false);
        setFloat("renderscale", "scale", 100.0f);
    } else if (preset == "Balanced") {
        enable("fpsboost", false);
        enable("maxfps", true);
        setEnum("maxfps", "limit", 2); // 60 FPS
        enable("thermalguard", true);
        enable("memorycleaner", true);
        setFloat("renderscale", "scale", 85.0f);
    } else if (preset == "Vivo-Lite FPS") {
        // FpsBoost::onEnable disables heavy post-FX, sets the FPS cap and enables the guards.
        enable("fpsboost", true);
        enable("maxfps", true);
        setEnum("maxfps", "limit", 2);
        enable("thermalguard", true);
        enable("memorycleaner", true);
        setFloat("renderscale", "scale", 70.0f);
    } else {
        SX_LOGW("applyRenderPreset: unknown preset '%s'", preset.c_str());
        return;
    }
    mm.saveActive();
    SX_LOGI("Render preset applied: %s", preset.c_str());
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_shutdown(JNIEnv*, jclass) {
    if (!g_coreReady.exchange(false)) return;
    SX_LOGI("SkyNox shutdown requested");
    saveOnExit();
    skynox::EGLHook::uninstall();
    skynox::InputInterceptor::uninstall();
    skynox::ImGuiRenderer::get().shutdown();
    skynox::ShaderPipeline::get().shutdown();
    skynox::ScreenshotCapture::waitPending();
    skynox::HookManager::removeAll();
    SX_LOGI("SkyNox shutdown complete");
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_hostPointer(JNIEnv*, jclass, jfloat x, jfloat y, jint phase) {
    skynox::InputInterceptor::postExternalPointer(x, y, phase);
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_hostSetForeground(JNIEnv*, jclass, jboolean active) {
    const bool on = active == JNI_TRUE;
    // Registers/unregisters this GL thread as the frame host (preview-host gating) and toggles
    // the foreground flag that gates the AInputQueue consumption path.
    skynox::EGLHook::setHostThread(on);
    skynox::g_rt.gameForeground.store(on);
    if (on) {
        skynox::g_rt.clickGuiOpen.store(false);
        skynox::g_rt.hudEditorOpen.store(false);
        skynox::g_rt.modalOpen.store(false);
        skynox::InputInterceptor::resetTransientState();
        skynox::EGLHook::resetFrameTiming();
    }
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_releaseHooks(JNIEnv*, jclass) {
    // Preview-host teardown: removes the EGL/input hooks and frees GL-side resources (ImGui
    // context, FBOs, textures) without touching the module/profile state, so the launcher keeps
    // working and a later preview session re-initialises cleanly. Call on the host GL thread.
    if (!g_coreReady.load()) return;
    skynox::EGLHook::uninstall();
    skynox::InputInterceptor::uninstall();
    skynox::ImGuiRenderer::get().shutdown();
    skynox::ShaderPipeline::get().invalidate();
    skynox::ScreenshotCapture::waitPending();
    SX_LOGI("Preview host hooks released");
}

JNIEXPORT void JNICALL
Java_com_rocksky_skynox_bridge_SkyNoxBridge_hostKey(JNIEnv*, jclass, jint keyCode, jboolean shift, jboolean down) {
    skynox::InputInterceptor::postExternalKey(static_cast<int>(keyCode), shift == JNI_TRUE, down == JNI_TRUE);
}

} // extern "C"
