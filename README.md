# SkyNox Client for MCPE

A Minecraft Bedrock utility client for Android (arm64-v8a): a Jetpack Compose launcher, a C++20
native core (`libskynox.so`) that hooks into an OpenGL ES 3 frame via ShadowHook, a Dear ImGui
ClickGUI with a drag-and-drop HUD editor, a GLES3 post-processing chain, and 101 modules across
Visual, HUD, Performance, PvP and Utility.

**No overlay windows. No root. No ads. No telemetry. Zero emojis - vector icons only.**

```
Author: RockSky1 (Shivam)    Package: com.rocksky.skynox    Version: 1.0.0
```

---

## What actually works, and what does not

This project is delivered with **complete, real code and an honest status report**. Nothing in the
codebase fakes success, and no memory address is ever invented.

### Fully functional (runs on-device today)

| Area | Details |
| --- | --- |
| Compose launcher | Home / Modules / Profiles / Servers / Logs / Settings rail, animated brand backdrop, crash-recovery dialog, safe-mode guard, real device stats |
| Native core | `initCore`, module registry (101 modules), JSON profile store (`profiles.json`), per-server bindings, favorites, `skynox.log` logger, `native_crash.log` tombstone handler (SIGSEGV/SIGABRT/... with `_Unwind_Backtrace`) |
| PatternScanner | Real ELF64 AOB scanner (`dl_iterate_phdr` + executable PT_LOAD segments, IDA-style `??` wildcards), version-keyed `signatures.json` registry, graceful "no signature" fallback with logging |
| **Preview Host** | A SkyNox-owned GLES3 surface where the **entire native stack is live**: hooked `eglSwapBuffers`, per-frame module ticks, the real post-FX chain (motion blur, bloom, colour grading, sharpen, vignette, chromatic aberration), the HUD, the floating chip and the full ClickGUI - all rendered over a real animated GL scene. Touch/key events are routed through the same event pipeline the in-game path uses |
| ClickGUI | Sidebar categories, live search, Enabled-Only filter, glass card grid, per-module settings drawer (sliders, segmented enums, HSV colour picker + HEX + chroma, keybind/touch-button binders, reset, actions), Profiles / Settings / Calculator / Notes / Crash Log / Favorites panels |
| HUD editor | Drag with grid snap + magnetic center/edge guides, per-widget scale/opacity/hide, inspector pill |
| HUD modules | FPS, 1% low, CPS, keystrokes, RAM, battery, clock, watermark, server display and more - all real runtime data |
| Utility modules | Server list pings (real RakNet unconnected ping over UDP), calculator with Nether 1:8 portal math, notes, screenshot capture (`glReadPixels` -> async zlib PNG), streamer mode, crash log viewer |
| Performance modules | FPS limiter, thermal guard, memory cleaner (`malloc_trim`/`mallopt(M_PURGE)`), FPS Boost preset, render presets (Ultra / Balanced / Vivo-Lite FPS) |
| Post-FX modules | All shader-based visual modules genuinely render on the Preview Host surface |

### Engine-gated (present, honest, inactive)

PvP/memory-read modules (ToggleSprint, SnapLook, HitSounds, ArmorHUD player reads, coordinates,
biome, TPS, waypoints-from-game, and every module marked `ENGINE` in the UI) require AOB
signatures for the installed Minecraft build. **No signatures are bundled** - Minecraft's
`libminecraftpe.so` is PairIP-protected and ships with only `JNI_OnLoad` exported, so no pattern
could be honestly verified for it. These modules stay in the catalog, show "Needs engine
signature" with the exact reason, and never touch game memory. To activate them, add verified
patterns to `app/src/main/assets/signatures/signatures.json` under your game's `versionCode` -
no code changes needed.

### Experimental (attempted for real, honestly reported)

`GameHostActivity` performs the actual in-process hosting attempt: it resolves the installed
Minecraft base + split APKs, builds a merged `DexClassLoader` across them and tries to load
`com.mojang.minecraftpe.MainActivity`. On any unrooted device this stops at Android's process
isolation - activities can only run inside the process of the app that owns them - and the
status screen says exactly that, then offers the Preview Host (everything above) or a normal
Minecraft launch. SkyNox installs **no hooks** when launching the external Minecraft app:
they could not reach another process and would only risk corrupting this app's own UI.

---

## Build

GitHub Actions is the supported build path (the APK needs the Android SDK + NDK 26.3):

1. Push this repository to GitHub.
2. `.github/workflows/build.yml` runs on push to `main` (or via *Run workflow*).
3. Download the `SkyNox-ARM64` artifact (`SkyNox.apk`).

Local build (needs Android SDK 34, NDK 26.3.11579264, CMake 3.22.1, JDK 17):

```bash
./gradlew :app:assembleRelease
```

The release APK is debug-signed so it installs directly for personal testing.

---

## Project layout

```
app/src/main/
├── AndroidManifest.xml          No SYSTEM_ALERT_WINDOW permission anywhere
├── assets/
│   ├── fonts/                   Inter Regular/Bold (loaded from C++ via AAssetManager)
│   ├── shaders/                 Reference copies of the embedded GLSL passes
│   └── signatures/              AOB signature registry (no fake patterns bundled)
├── cpp/
│   ├── main.cpp                 JNI_OnLoad, SkyNoxBridge methods, tombstone handler
│   ├── core/                    Logger, GameState, PatternScanner, HookManager (ShadowHook),
│   │                            ConfigManager, InputInterceptor (AInputQueue + host path)
│   ├── graphics/                EGLHook (eglSwapBuffers), ShaderPipeline, PostFX/ passes,
│   │                            ScreenshotCapture, GLUtil
│   ├── modules/                 Module contract, ModuleManager, 101 modules in
│   │                            visual/ hud/ performance/ pvp/ utility/
│   ├── ui/                      ImGuiRenderer, SkyNoxTheme, VectorIcons, ClickGUI, HudEditor
│   └── third_party/imgui/       Dear ImGui 1.91.5 (+ nlohmann/json.hpp)
└── java/com/rocksky/skynox/
    ├── SkyNoxApp.kt
    ├── bridge/                  SkyNoxBridge (JNI), MinecraftLocator, CoreController,
    │                            DeviceStats, ServerPinger (RakNet), InProcessHost
    ├── launcher/                MainActivity, GameHostActivity, SafeModeGuard, PreviewScene
    └── ui/                      theme/, components/, screens/ (Compose launcher)
```

## Legal note

SkyNox is a client-side utility for Minecraft Bedrock. It does not bypass server-side
anti-cheat, does not modify the Minecraft APK, and is not affiliated with Mojang. Use the
PvP/visual modules with the fair-play defaults and respect the rules of the servers you join.
