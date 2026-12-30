#include "core/InputInterceptor.hpp"
#include "core/GameState.hpp"
#include "core/HookManager.hpp"
#include "core/Logger.hpp"
#include "modules/ModuleManager.hpp"
#include "ui/HudEditor.hpp"

#include <android/input.h>
#include <android/keycodes.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <mutex>
#include <vector>

namespace skynox {
namespace {

using GetEventFn = int32_t (*)(AInputQueue*, AInputEvent**);
using PreDispatchFn = int32_t (*)(AInputQueue*, AInputEvent*);
using FinishEventFn = void (*)(AInputQueue*, AInputEvent*, int32_t);

GetEventFn g_origGetEvent = nullptr;
PreDispatchFn g_origPreDispatch = nullptr;
FinishEventFn g_origFinishEvent = nullptr;
bool g_installed = false;

// Event currently handed out by getEvent, waiting for preDispatchEvent on the same thread.
thread_local AInputEvent* t_pendingEvent = nullptr;
thread_local bool t_consumePending = false;

// UI event queue (input thread -> GL thread).
std::mutex g_eventMutex;
std::vector<UiEvent> g_events;

void pushEvent(const UiEvent& ev) {
    std::lock_guard<std::mutex> lock(g_eventMutex);
    if (g_events.size() < 512) g_events.push_back(ev);
}

void pushMousePos(float x, float y) {
    UiEvent ev;
    ev.type = UiEvent::Type::MousePos;
    ev.x = x;
    ev.y = y;
    pushEvent(ev);
}

void pushMouseButton(int button, bool down, float x, float y) {
    UiEvent ev;
    ev.type = UiEvent::Type::MouseButton;
    ev.button = button;
    ev.down = down;
    ev.x = x;
    ev.y = y;
    pushEvent(ev);
}

// ---- pointer tracking ------------------------------------------------------------------------
int g_activeUiPointer = -1;
bool g_chipPressed = false;
int g_chipPointer = -1;
float g_chipDownX = 0.0f, g_chipDownY = 0.0f;
float g_chipStartX = 0.0f, g_chipStartY = 0.0f;
bool g_chipMoved = false;
int g_quickPointer = -1;   // pointer currently holding a quick touch button (events consumed)

// ---- CPS / keystrokes ------------------------------------------------------------------------
std::deque<int64_t> g_leftTaps;
std::deque<int64_t> g_rightTaps;
int64_t g_lmbUntil = 0;
int64_t g_rmbUntil = 0;

int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void trimTaps(std::deque<int64_t>& q, int64_t now) {
    while (!q.empty() && now - q.front() > 1000) q.pop_front();
}

void refreshCps(int64_t now) {
    trimTaps(g_leftTaps, now);
    trimTaps(g_rightTaps, now);
    g_rt.cpsLeft.store(static_cast<int>(g_leftTaps.size()));
    g_rt.cpsRight.store(static_cast<int>(g_rightTaps.size()));
}

void clearKeyMaskBit(uint32_t bit) {
    uint32_t cur = g_rt.keyMask.load();
    while ((cur & bit) && !g_rt.keyMask.compare_exchange_weak(cur, cur & ~bit)) {}
}

bool uiOpen() {
    return g_rt.clickGuiOpen.load() || g_rt.hudEditorOpen.load() || g_rt.modalOpen.load();
}

// ---- key mapping -----------------------------------------------------------------------------
int mapKeyToImGui(int keycode) {
    switch (keycode) {
        case AKEYCODE_BACK: return ImGuiKey_Escape;
        case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER: return ImGuiKey_Enter;
        case AKEYCODE_DEL: return ImGuiKey_Backspace;
        case AKEYCODE_FORWARD_DEL: return ImGuiKey_Delete;
        case AKEYCODE_TAB: return ImGuiKey_Tab;
        case AKEYCODE_DPAD_LEFT: return ImGuiKey_LeftArrow;
        case AKEYCODE_DPAD_RIGHT: return ImGuiKey_RightArrow;
        case AKEYCODE_DPAD_UP: return ImGuiKey_UpArrow;
        case AKEYCODE_DPAD_DOWN: return ImGuiKey_DownArrow;
        case AKEYCODE_MOVE_HOME: return ImGuiKey_Home;
        case AKEYCODE_MOVE_END: return ImGuiKey_End;
        case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: return ImGuiKey_LeftShift;
        case AKEYCODE_CTRL_LEFT: case AKEYCODE_CTRL_RIGHT: return ImGuiKey_LeftCtrl;
        case AKEYCODE_ALT_LEFT: case AKEYCODE_ALT_RIGHT: return ImGuiKey_LeftAlt;
        case AKEYCODE_SPACE: return ImGuiKey_Space;
        case AKEYCODE_COMMA: return ImGuiKey_Comma;
        case AKEYCODE_PERIOD: return ImGuiKey_Period;
        case AKEYCODE_MINUS: return ImGuiKey_Minus;
        case AKEYCODE_EQUALS: return ImGuiKey_Equal;
        case AKEYCODE_LEFT_BRACKET: return ImGuiKey_LeftBracket;
        case AKEYCODE_RIGHT_BRACKET: return ImGuiKey_RightBracket;
        case AKEYCODE_BACKSLASH: return ImGuiKey_Backslash;
        case AKEYCODE_SEMICOLON: return ImGuiKey_Semicolon;
        case AKEYCODE_APOSTROPHE: return ImGuiKey_Apostrophe;
        case AKEYCODE_SLASH: return ImGuiKey_Slash;
        case AKEYCODE_GRAVE: return ImGuiKey_GraveAccent;
        case AKEYCODE_0: return ImGuiKey_0;
        case AKEYCODE_1: return ImGuiKey_1;
        case AKEYCODE_2: return ImGuiKey_2;
        case AKEYCODE_3: return ImGuiKey_3;
        case AKEYCODE_4: return ImGuiKey_4;
        case AKEYCODE_5: return ImGuiKey_5;
        case AKEYCODE_6: return ImGuiKey_6;
        case AKEYCODE_7: return ImGuiKey_7;
        case AKEYCODE_8: return ImGuiKey_8;
        case AKEYCODE_9: return ImGuiKey_9;
        case AKEYCODE_A: return ImGuiKey_A;
        case AKEYCODE_B: return ImGuiKey_B;
        case AKEYCODE_C: return ImGuiKey_C;
        case AKEYCODE_D: return ImGuiKey_D;
        case AKEYCODE_E: return ImGuiKey_E;
        case AKEYCODE_F: return ImGuiKey_F;
        case AKEYCODE_G: return ImGuiKey_G;
        case AKEYCODE_H: return ImGuiKey_H;
        case AKEYCODE_I: return ImGuiKey_I;
        case AKEYCODE_J: return ImGuiKey_J;
        case AKEYCODE_K: return ImGuiKey_K;
        case AKEYCODE_L: return ImGuiKey_L;
        case AKEYCODE_M: return ImGuiKey_M;
        case AKEYCODE_N: return ImGuiKey_N;
        case AKEYCODE_O: return ImGuiKey_O;
        case AKEYCODE_P: return ImGuiKey_P;
        case AKEYCODE_Q: return ImGuiKey_Q;
        case AKEYCODE_R: return ImGuiKey_R;
        case AKEYCODE_S: return ImGuiKey_S;
        case AKEYCODE_T: return ImGuiKey_T;
        case AKEYCODE_U: return ImGuiKey_U;
        case AKEYCODE_V: return ImGuiKey_V;
        case AKEYCODE_W: return ImGuiKey_W;
        case AKEYCODE_X: return ImGuiKey_X;
        case AKEYCODE_Y: return ImGuiKey_Y;
        case AKEYCODE_Z: return ImGuiKey_Z;
        default: return 0;
    }
}

// Printable character for the key (used for ImGui text input). Returns 0 for non-text keys.
unsigned int keyToChar(int keycode, bool shift) {
    if (keycode >= AKEYCODE_A && keycode <= AKEYCODE_Z) {
        char c = static_cast<char>('a' + (keycode - AKEYCODE_A));
        if (shift) c = static_cast<char>(c - 'a' + 'A');
        return static_cast<unsigned int>(c);
    }
    if (keycode >= AKEYCODE_0 && keycode <= AKEYCODE_9) {
        const char* plain = "0123456789";
        const char* shifted = ")!@#$%^&*(";
        char c = shift ? shifted[keycode - AKEYCODE_0] : plain[keycode - AKEYCODE_0];
        return static_cast<unsigned int>(c);
    }
    switch (keycode) {
        case AKEYCODE_SPACE: return ' ';
        case AKEYCODE_COMMA: return shift ? '<' : ',';
        case AKEYCODE_PERIOD: return shift ? '>' : '.';
        case AKEYCODE_MINUS: return shift ? '_' : '-';
        case AKEYCODE_EQUALS: return shift ? '+' : '=';
        case AKEYCODE_LEFT_BRACKET: return shift ? '{' : '[';
        case AKEYCODE_RIGHT_BRACKET: return shift ? '}' : ']';
        case AKEYCODE_BACKSLASH: return shift ? '|' : '\\';
        case AKEYCODE_SEMICOLON: return shift ? ':' : ';';
        case AKEYCODE_APOSTROPHE: return shift ? '"' : '\'';
        case AKEYCODE_SLASH: return shift ? '?' : '/';
        case AKEYCODE_GRAVE: return shift ? '~' : '`';
        case AKEYCODE_AT: return '@';
        default: return 0;
    }
}

void handleModuleKeybind(int keycode) {
    auto& mm = ModuleManager::get();
    for (const auto& up : mm.modules()) {
        Module* m = up.get();
        if (!m->keybindEnabled || m->keyCode != keycode) continue;
        if (m->hasAction()) {
            m->onAction();
        } else {
            mm.setEnabled(m, !m->enabled);
        }
        SX_LOGI("Keybind: %s -> %s", m->id().c_str(), m->hasAction() ? "action" : (m->enabled ? "on" : "off"));
    }
}

// ---- touch handling --------------------------------------------------------------------------
void setKeystrokeBit(int bit, bool down) {
    uint32_t cur = g_rt.keyMask.load();
    if (down) cur |= (1u << bit); else cur &= ~(1u << bit);
    g_rt.keyMask.store(cur);
}

bool handleChipTap() {
    if (g_rt.modalOpen.load()) {
        g_rt.modalOpen.store(false);
        return true;
    }
    if (g_rt.hudEditorOpen.load()) {
        g_rt.hudEditorOpen.store(false);
        return true;
    }
    if (g_rt.clickGuiOpen.load()) {
        g_rt.clickGuiOpen.store(false);
        return true;
    }
    g_rt.clickGuiOpen.store(true);
    return true;
}

bool handleMotionEvent(AInputEvent* event) {
    const int32_t action = AMotionEvent_getAction(event);
    const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    const size_t pointerIndex = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                                    AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const size_t pointerCount = AMotionEvent_getPointerCount(event);
    const int64_t time = nowMs();
    const float screenW = static_cast<float>(g_rt.screenW.load());
    const float screenH = static_cast<float>(g_rt.screenH.load());
    const bool ui = uiOpen();

    if (masked == AMOTION_EVENT_ACTION_DOWN || masked == AMOTION_EVENT_ACTION_POINTER_DOWN) {
        const float x = AMotionEvent_getX(event, pointerIndex);
        const float y = AMotionEvent_getY(event, pointerIndex);
        if (ui) {
            if (g_activeUiPointer < 0) {
                g_activeUiPointer = static_cast<int>(pointerIndex);
                pushMousePos(x, y);
                pushMouseButton(0, true, x, y);
            }
            return true;
        }
        if (masked == AMOTION_EVENT_ACTION_DOWN && g_rt.chipSize.load() > 0.0f) {
            const float cx = g_rt.chipX.load() + g_rt.chipSize.load() * 0.5f;
            const float cy = g_rt.chipY.load() + g_rt.chipSize.load() * 0.5f;
            const float r = g_rt.chipSize.load() * 0.66f;
            const float dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= r * r) {
                g_chipPressed = true;
                g_chipPointer = static_cast<int>(pointerIndex);
                g_chipDownX = x;
                g_chipDownY = y;
                g_chipStartX = g_rt.chipX.load();
                g_chipStartY = g_rt.chipY.load();
                g_chipMoved = false;
                return true;
            }
            // Quick touch buttons bound in the ClickGUI settings drawer (right edge of the HUD).
            // The tap is consumed and queued as a module toggle for the next rendered frame.
            if (ui::hitTestQuickButton(x, y)) {
                g_quickPointer = static_cast<int>(pointerIndex);
                return true;
            }
            // Gameplay tap: feed CPS + keystrokes (the event itself passes through untouched).
            if (x < screenW * 0.45f) {
                g_leftTaps.push_back(time);
                g_lmbUntil = time + 90;
                setKeystrokeBit(6, true);
            } else {
                g_rightTaps.push_back(time);
                g_rmbUntil = time + 90;
                setKeystrokeBit(7, true);
            }
            refreshCps(time);
        }
        return false;
    }

    if (masked == AMOTION_EVENT_ACTION_MOVE) {
        size_t idx = 0;
        if (g_activeUiPointer >= 0 && static_cast<size_t>(g_activeUiPointer) < pointerCount) {
            idx = static_cast<size_t>(g_activeUiPointer);
        }
        const float x = AMotionEvent_getX(event, idx);
        const float y = AMotionEvent_getY(event, idx);
        if (ui) {
            if (g_activeUiPointer >= 0) pushMousePos(x, y);
            return true;
        }
        if (g_quickPointer >= 0 && static_cast<size_t>(g_quickPointer) < pointerCount) {
            return true;
        }
        if (g_chipPressed) {
            const float dx = x - g_chipDownX;
            const float dy = y - g_chipDownY;
            const float thresh = std::max(10.0f, g_rt.chipSize.load() * 0.18f);
            if (!g_chipMoved && (fabsf(dx) > thresh || fabsf(dy) > thresh)) g_chipMoved = true;
            if (g_chipMoved) {
                const float size = g_rt.chipSize.load();
                const float nx = std::clamp(g_chipStartX + dx, 4.0f, std::max(4.0f, screenW - size - 4.0f));
                const float ny = std::clamp(g_chipStartY + dy, 4.0f, std::max(4.0f, screenH - size - 4.0f));
                g_rt.chipX.store(nx);
                g_rt.chipY.store(ny);
            }
            return true;
        }
        return false;
    }

    if (masked == AMOTION_EVENT_ACTION_UP || masked == AMOTION_EVENT_ACTION_POINTER_UP) {
        const float x = AMotionEvent_getX(event, pointerIndex);
        const float y = AMotionEvent_getY(event, pointerIndex);
        if (g_activeUiPointer == static_cast<int>(pointerIndex)) {
            pushMousePos(x, y);
            pushMouseButton(0, false, x, y);
            g_activeUiPointer = -1;
        }
        if (g_quickPointer == static_cast<int>(pointerIndex)) {
            g_quickPointer = -1;
            return true;
        }
        if (g_chipPressed && (masked == AMOTION_EVENT_ACTION_UP || g_chipPointer == static_cast<int>(pointerIndex))) {
            const bool wasTap = !g_chipMoved;
            g_chipPressed = false;
            g_chipPointer = -1;
            if (wasTap) handleChipTap();
            return true;
        }
        return ui;
    }

    if (masked == AMOTION_EVENT_ACTION_CANCEL) {
        if (g_activeUiPointer >= 0) {
            pushMouseButton(0, false, 0.0f, 0.0f);
            g_activeUiPointer = -1;
        }
        g_chipPressed = false;
        g_chipPointer = -1;
        g_quickPointer = -1;
        return ui;
    }
    return ui;
}

bool handleKeyEvent(AInputEvent* event) {
    const int32_t keycode = AKeyEvent_getKeyCode(event);
    const int32_t action = AKeyEvent_getAction(event);
    // Volume keys always belong to the system / game.
    if (keycode == AKEYCODE_VOLUME_UP || keycode == AKEYCODE_VOLUME_DOWN || keycode == AKEYCODE_VOLUME_MUTE ||
        keycode == AKEYCODE_POWER) {
        return false;
    }
    if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return uiOpen();
    const bool down = action == AKEY_EVENT_ACTION_DOWN;
    const int meta = AKeyEvent_getMetaState(event);
    const bool shift = (meta & (AMETA_SHIFT_ON | AMETA_SHIFT_LEFT_ON | AMETA_SHIFT_RIGHT_ON)) != 0;

    if (uiOpen()) {
        UiEvent ev;
        ev.type = UiEvent::Type::Key;
        ev.down = down;
        ev.androidKey = keycode;
        ev.imguiKey = mapKeyToImGui(keycode);
        pushEvent(ev);
        if (down) {
            const unsigned int cp = keyToChar(keycode, shift);
            if (cp != 0) {
                UiEvent te;
                te.type = UiEvent::Type::Text;
                te.codepoint = cp;
                pushEvent(te);
            }
        }
        return true;
    }

    // Keystroke HUD bits: W A S D SPACE SHIFT.
    if (down || action == AKEY_EVENT_ACTION_UP) {
        switch (keycode) {
            case AKEYCODE_W: setKeystrokeBit(0, down); break;
            case AKEYCODE_A: setKeystrokeBit(1, down); break;
            case AKEYCODE_S: setKeystrokeBit(2, down); break;
            case AKEYCODE_D: setKeystrokeBit(3, down); break;
            case AKEYCODE_SPACE: setKeystrokeBit(4, down); break;
            case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: setKeystrokeBit(5, down); break;
            default: break;
        }
    }
    if (down) handleModuleKeybind(keycode);
    return false;
}

bool shouldConsume(AInputEvent* event) {
    if (!event) return false;
    const int32_t type = AInputEvent_getType(event);
    if (type == AINPUT_EVENT_TYPE_MOTION) return handleMotionEvent(event);
    if (type == AINPUT_EVENT_TYPE_KEY) return handleKeyEvent(event);
    return false;
}

// ---- ShadowHook trampolines ------------------------------------------------------------------
int32_t hook_getEvent(AInputQueue* queue, AInputEvent** outEvent) {
    const int32_t rc = g_origGetEvent ? g_origGetEvent(queue, outEvent) : -1;
    if (rc == 0 && outEvent && *outEvent && g_rt.gameForeground.load()) {
        t_pendingEvent = *outEvent;
        t_consumePending = shouldConsume(*outEvent);
    } else {
        t_pendingEvent = nullptr;
        t_consumePending = false;
    }
    return rc;
}

int32_t hook_preDispatchEvent(AInputQueue* queue, AInputEvent* event) {
    if (event && event == t_pendingEvent && t_consumePending) {
        t_pendingEvent = nullptr;
        t_consumePending = false;
        // Event was fully handled by SkyNox: finish it ourselves and tell the caller not to
        // dispatch it to the game.
        if (g_origFinishEvent) g_origFinishEvent(queue, event, 1);
        return 1;
    }
    return g_origPreDispatch ? g_origPreDispatch(queue, event) : 0;
}

void hook_finishEvent(AInputQueue* queue, AInputEvent* event, int32_t handled) {
    if (event == t_pendingEvent) {
        t_pendingEvent = nullptr;
        t_consumePending = false;
    }
    if (g_origFinishEvent) g_origFinishEvent(queue, event, handled);
}

} // namespace

bool InputInterceptor::install() {
    if (g_installed) return true;
    bool any = false;
    if (HookManager::installSymbol("libandroid.so", "AInputQueue_getEvent",
                                   reinterpret_cast<void*>(&hook_getEvent),
                                   reinterpret_cast<void**>(&g_origGetEvent))) {
        any = true;
    }
    if (HookManager::installSymbol("libandroid.so", "AInputQueue_preDispatchEvent",
                                   reinterpret_cast<void*>(&hook_preDispatchEvent),
                                   reinterpret_cast<void**>(&g_origPreDispatch))) {
        any = true;
    }
    if (HookManager::installSymbol("libandroid.so", "AInputQueue_finishEvent",
                                   reinterpret_cast<void*>(&hook_finishEvent),
                                   reinterpret_cast<void**>(&g_origFinishEvent))) {
        any = true;
    }
    g_installed = any;
    if (!any) SX_LOGW("InputInterceptor: AInputQueue hooks unavailable; in-game UI stays closed");
    else SX_LOGI("InputInterceptor: AInputQueue hooks installed");
    return any;
}

void InputInterceptor::uninstall() {
    if (!g_installed) return;
    HookManager::remove(reinterpret_cast<void*>(&hook_getEvent));
    HookManager::remove(reinterpret_cast<void*>(&hook_preDispatchEvent));
    HookManager::remove(reinterpret_cast<void*>(&hook_finishEvent));
    g_origGetEvent = nullptr;
    g_origPreDispatch = nullptr;
    g_origFinishEvent = nullptr;
    g_installed = false;
}

bool InputInterceptor::installed() {
    return g_installed;
}

std::vector<UiEvent> InputInterceptor::drainUiEvents() {
    std::lock_guard<std::mutex> lock(g_eventMutex);
    std::vector<UiEvent> out;
    out.swap(g_events);
    return out;
}

void InputInterceptor::tick(int64_t now) {
    refreshCps(now);
    if (g_lmbUntil != 0 && now > g_lmbUntil) {
        g_lmbUntil = 0;
        clearKeyMaskBit(1u << 6);
    }
    if (g_rmbUntil != 0 && now > g_rmbUntil) {
        g_rmbUntil = 0;
        clearKeyMaskBit(1u << 7);
    }
    // If the UI was closed behind our back (e.g. state reset), drop pointer capture.
    if (!uiOpen() && g_activeUiPointer >= 0) {
        pushMouseButton(0, false, 0.0f, 0.0f);
        g_activeUiPointer = -1;
    }
    if (!uiOpen() && g_chipPressed) {
        g_chipPressed = false;
        g_chipPointer = -1;
    }
}

void InputInterceptor::resetTransientState() {
    std::lock_guard<std::mutex> lock(g_eventMutex);
    g_events.clear();
    g_activeUiPointer = -1;
    g_chipPressed = false;
    g_chipPointer = -1;
    g_quickPointer = -1;
    g_rt.keyMask.store(0);
}

// ---- external host input ----------------------------------------------------------------------
// The preview host (GameHostActivity + GLSurfaceView) receives touches through the Android View
// system, so its AInputQueue is never used. These two entry points run the same routing as the
// AInputQueue hooks: UI open -> Dear ImGui, UI closed -> floating chip drag/tap, quick touch
// buttons, CPS counters, keystroke HUD bits and module keybinds. Called on the UI thread; the
// event queue itself is consumed later on the GL thread by drainUiEvents().

void InputInterceptor::postExternalPointer(float x, float y, int phase) {
    const int64_t time = nowMs();
    const float screenW = static_cast<float>(g_rt.screenW.load());
    const bool ui = uiOpen();

    switch (phase) {
        case 0: { // ACTION_DOWN
            if (ui) {
                if (g_activeUiPointer < 0) {
                    g_activeUiPointer = 0;
                    pushMousePos(x, y);
                    pushMouseButton(0, true, x, y);
                }
                return;
            }
            if (g_rt.chipSize.load() > 0.0f) {
                const float cx = g_rt.chipX.load() + g_rt.chipSize.load() * 0.5f;
                const float cy = g_rt.chipY.load() + g_rt.chipSize.load() * 0.5f;
                const float r = g_rt.chipSize.load() * 0.66f;
                const float dx = x - cx, dy = y - cy;
                if (dx * dx + dy * dy <= r * r) {
                    g_chipPressed = true;
                    g_chipPointer = 0;
                    g_chipDownX = x;
                    g_chipDownY = y;
                    g_chipStartX = g_rt.chipX.load();
                    g_chipStartY = g_rt.chipY.load();
                    g_chipMoved = false;
                    return;
                }
                if (ui::hitTestQuickButton(x, y)) {
                    g_quickPointer = 0;
                    return;
                }
                if (x < screenW * 0.45f) {
                    g_leftTaps.push_back(time);
                    g_lmbUntil = time + 90;
                    setKeystrokeBit(6, true);
                } else {
                    g_rightTaps.push_back(time);
                    g_rmbUntil = time + 90;
                    setKeystrokeBit(7, true);
                }
                refreshCps(time);
            }
            return;
        }
        case 1: { // ACTION_MOVE
            if (ui) {
                if (g_activeUiPointer >= 0) pushMousePos(x, y);
                return;
            }
            if (g_chipPressed) {
                const float dx = x - g_chipDownX;
                const float dy = y - g_chipDownY;
                const float thresh = std::max(10.0f, g_rt.chipSize.load() * 0.18f);
                if (!g_chipMoved && (fabsf(dx) > thresh || fabsf(dy) > thresh)) g_chipMoved = true;
                if (g_chipMoved) {
                    const float size = g_rt.chipSize.load();
                    const float screenH = static_cast<float>(g_rt.screenH.load());
                    const float nx = std::clamp(g_chipStartX + dx, 4.0f, std::max(4.0f, screenW - size - 4.0f));
                    const float ny = std::clamp(g_chipStartY + dy, 4.0f, std::max(4.0f, screenH - size - 4.0f));
                    g_rt.chipX.store(nx);
                    g_rt.chipY.store(ny);
                }
            }
            return;
        }
        case 2: { // ACTION_UP
            if (g_activeUiPointer == 0) {
                pushMousePos(x, y);
                pushMouseButton(0, false, x, y);
                g_activeUiPointer = -1;
            }
            if (g_quickPointer == 0) {
                g_quickPointer = -1;
                return;
            }
            if (g_chipPressed) {
                const bool wasTap = !g_chipMoved;
                g_chipPressed = false;
                g_chipPointer = -1;
                if (wasTap) handleChipTap();
            }
            return;
        }
        default: { // CANCEL
            if (g_activeUiPointer >= 0) {
                pushMouseButton(0, false, 0.0f, 0.0f);
                g_activeUiPointer = -1;
            }
            g_chipPressed = false;
            g_chipPointer = -1;
            g_quickPointer = -1;
            return;
        }
    }
}

void InputInterceptor::postExternalKey(int androidKey, bool shift, bool down) {
    if (androidKey == AKEYCODE_VOLUME_UP || androidKey == AKEYCODE_VOLUME_DOWN ||
        androidKey == AKEYCODE_VOLUME_MUTE || androidKey == AKEYCODE_POWER) {
        return;
    }
    if (uiOpen()) {
        UiEvent ev;
        ev.type = UiEvent::Type::Key;
        ev.down = down;
        ev.androidKey = androidKey;
        ev.imguiKey = mapKeyToImGui(androidKey);
        pushEvent(ev);
        if (down) {
            const unsigned int cp = keyToChar(androidKey, shift);
            if (cp != 0) {
                UiEvent te;
                te.type = UiEvent::Type::Text;
                te.codepoint = cp;
                pushEvent(te);
            }
        }
        return;
    }
    switch (androidKey) {
        case AKEYCODE_W: setKeystrokeBit(0, down); break;
        case AKEYCODE_A: setKeystrokeBit(1, down); break;
        case AKEYCODE_S: setKeystrokeBit(2, down); break;
        case AKEYCODE_D: setKeystrokeBit(3, down); break;
        case AKEYCODE_SPACE: setKeystrokeBit(4, down); break;
        case AKEYCODE_SHIFT_LEFT: case AKEYCODE_SHIFT_RIGHT: setKeystrokeBit(5, down); break;
        default: break;
    }
    if (down) handleModuleKeybind(androidKey);
}

} // namespace skynox
