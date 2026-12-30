#include "modules/Module.hpp"
#include "modules/ModuleManager.hpp"
#include "modules/ModuleRegistrars.hpp"
#include "graphics/PostFX/PostFxPasses.hpp"
#include "core/GameState.hpp"
#include "core/Bridge.hpp"

#include <algorithm>
#include <cmath>

namespace skynox {
namespace {

// =============================================================================================
// Functional visual modules (GLES3 post-processing pipeline + in-surface overlays)
// =============================================================================================

class Fullbright : public Module {
public:
    std::string id() const override { return "fullbright"; }
    std::string name() const override { return "Fullbright"; }
    std::string description() const override { return "Lifts shadows and mid-tones for clear vision in caves, the Nether and underwater"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("strength", "Strength", 4.0f, 1.0f, 15.0f, "x");
        addEnum("mode", "Mode", 1, {"Gamma Lift", "Hybrid", "Aggressive"});
    }
    void onTick(float) override {
        float strength = getFloat("strength", 4.0f);
        int mode = getInt("mode", 1);
        if (mode == 1) strength *= 1.2f;
        else if (mode == 2) strength *= 1.55f;
        g_postfx.fullbright = true;
        g_postfx.fullbrightStrength = std::clamp(strength, 1.0f, 15.0f);
    }
};

class MotionBlur : public Module {
public:
    std::string id() const override { return "motionblur"; }
    std::string name() const override { return "Motion Blur"; }
    std::string description() const override { return "Real-time multi-frame accumulation blur driven by an offscreen FBO chain"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("intensity", "Intensity", 45.0f, 0.0f, 100.0f, "%");
        addEnum("quality", "Quality", 1, {"Fast (2-tap)", "Balanced", "Smooth (5-tap)"});
        addBool("adaptive", "FPS Adaptive Decay", true);
        addBool("disable_in_gui", "Disable In ClickGUI", false);
    }
    void onTick(float) override {
        if (getBool("disable_in_gui") && (g_rt.clickGuiOpen.load() || g_rt.hudEditorOpen.load())) return;
        g_postfx.motionBlur = true;
        g_postfx.motionBlurIntensity = std::clamp(getFloat("intensity", 45.0f) / 100.0f, 0.0f, 1.0f);
        g_postfx.motionBlurQuality = std::clamp(getInt("quality", 1), 0, 2);
        g_postfx.motionBlurAdaptive = getBool("adaptive", true);
    }
};

class Bloom : public Module {
public:
    std::string id() const override { return "bloom"; }
    std::string name() const override { return "Bloom / Glow"; }
    std::string description() const override { return "Selective bright-pass Gaussian bloom composited additively"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("threshold", "Threshold", 0.72f, 0.1f, 1.2f);
        addFloat("intensity", "Intensity", 0.55f, 0.0f, 2.0f);
        addFloat("radius", "Blur Radius", 1.0f, 0.25f, 3.0f);
    }
    void onTick(float) override {
        g_postfx.bloom = true;
        g_postfx.bloomThreshold = getFloat("threshold", 0.72f);
        g_postfx.bloomIntensity = getFloat("intensity", 0.55f);
        g_postfx.bloomRadius = getFloat("radius", 1.0f);
    }
};

class ColorGrading : public Module {
public:
    std::string id() const override { return "colorgrading"; }
    std::string name() const override { return "Color Grading"; }
    std::string description() const override { return "Saturation, contrast, brightness, vibrance and warmth/tint with presets"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addEnum("preset", "Preset", 0, {"Custom", "Vibrant", "Cold", "Cinematic", "SkyNox"});
        addFloat("saturation", "Saturation", 1.0f, 0.0f, 2.0f);
        addFloat("contrast", "Contrast", 1.0f, 0.5f, 1.8f);
        addFloat("brightness", "Brightness", 1.0f, 0.5f, 1.5f);
        addFloat("vibrance", "Vibrance", 0.0f, -1.0f, 1.0f);
        addFloat("warmth", "Warmth", 0.0f, -1.0f, 1.0f);
        addFloat("tint", "Tint", 0.0f, -1.0f, 1.0f);
    }
    void onSettingChanged(const std::string& settingId) override {
        if (settingId != "preset") return;
        switch (getInt("preset", 0)) {
            case 1: // Vibrant
                setFloat("saturation", 1.35f); setFloat("contrast", 1.08f); setFloat("brightness", 1.02f);
                setFloat("vibrance", 0.35f); setFloat("warmth", 0.05f); setFloat("tint", 0.0f); break;
            case 2: // Cold
                setFloat("saturation", 0.95f); setFloat("contrast", 1.06f); setFloat("brightness", 1.0f);
                setFloat("vibrance", 0.10f); setFloat("warmth", -0.25f); setFloat("tint", 0.05f); break;
            case 3: // Cinematic
                setFloat("saturation", 0.88f); setFloat("contrast", 1.12f); setFloat("brightness", 0.98f);
                setFloat("vibrance", 0.10f); setFloat("warmth", 0.22f); setFloat("tint", -0.04f); break;
            case 4: // SkyNox
                setFloat("saturation", 1.22f); setFloat("contrast", 1.08f); setFloat("brightness", 1.02f);
                setFloat("vibrance", 0.28f); setFloat("warmth", 0.08f); setFloat("tint", 0.06f); break;
            default: break; // Custom keeps current values.
        }
    }
    void onTick(float) override {
        g_postfx.colorGrade = true;
        g_postfx.saturation = getFloat("saturation", 1.0f);
        g_postfx.contrast = getFloat("contrast", 1.0f);
        g_postfx.brightness = getFloat("brightness", 1.0f);
        g_postfx.vibrance = getFloat("vibrance", 0.0f);
        g_postfx.warmth = getFloat("warmth", 0.0f);
        g_postfx.tint = getFloat("tint", 0.0f);
    }
};

class Sharpen : public Module {
public:
    std::string id() const override { return "sharpen"; }
    std::string name() const override { return "Sharpen (CAS-like)"; }
    std::string description() const override { return "Contrast adaptive sharpening for crisp textures at lower render scales"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addFloat("sharpness", "Sharpness", 0.4f, 0.0f, 1.0f); }
    void onTick(float) override {
        g_postfx.sharpen = true;
        g_postfx.sharpness = getFloat("sharpness", 0.4f);
    }
};

class Vignette : public Module {
public:
    std::string id() const override { return "vignette"; }
    std::string name() const override { return "Vignette"; }
    std::string description() const override { return "Subtle dark or SkyNox-tinted edge darkening"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("intensity", "Intensity", 0.35f, 0.0f, 1.0f);
        addFloat("softness", "Softness", 0.5f, 0.0f, 1.0f);
        addColor("color", "Color", {0.06f, 0.04f, 0.10f, 1.0f});
    }
    void onTick(float) override {
        g_postfx.vignette = true;
        g_postfx.vignetteIntensity = getFloat("intensity", 0.35f);
        g_postfx.vignetteSoftness = getFloat("softness", 0.5f);
        Color4 c = getColor("color");
        g_postfx.vignetteR = c.r; g_postfx.vignetteG = c.g; g_postfx.vignetteB = c.b;
    }
};

class ChromaticAberration : public Module {
public:
    std::string id() const override { return "chromaticaberration"; }
    std::string name() const override { return "Chromatic Aberration"; }
    std::string description() const override { return "Radial RGB lens split in the final composite"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addFloat("strength", "Strength", 0.25f, 0.0f, 1.0f); }
    void onTick(float) override {
        g_postfx.chroma = true;
        g_postfx.chromaStrength = getFloat("strength", 0.25f);
    }
};

class Zoom : public Module {
public:
    std::string id() const override { return "zoom"; }
    std::string name() const override { return "Zoom"; }
    std::string description() const override { return "Digital optical zoom with eased transition (use the action button or keybind)"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("level", "Zoom Level", 4.0f, 2.0f, 10.0f, "x");
        addBool("smooth", "Smooth Transition", true);
    }
    bool hasAction() const override { return true; }
    void onAction() override { zooming_ = !zooming_; }
    void onDisable() override { zooming_ = false; current_ = 1.0f; }
    void onEnable() override { zooming_ = false; current_ = 1.0f; }
    void onTick(float dt) override {
        float target = zooming_ ? getFloat("level", 4.0f) : 1.0f;
        if (getBool("smooth", true)) {
            float speed = 12.0f;
            current_ += (target - current_) * std::min(1.0f, dt * speed);
            if (fabsf(target - current_) < 0.01f) current_ = target;
        } else {
            current_ = target;
        }
        if (current_ > 1.001f) {
            g_postfx.zoom = current_;
            g_rt.zoomFactor.store(current_);
        }
    }
private:
    bool zooming_ = false;
    float current_ = 1.0f;
};

class Crosshair : public Module {
public:
    std::string id() const override { return "crosshair"; }
    std::string name() const override { return "Crosshair Customizer"; }
    std::string description() const override { return "Vector crosshair replacing the vanilla look: cross, dot, circle, T or plus"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addEnum("shape", "Shape", 0, {"Cross", "Dot", "Circle", "T", "Plus"});
        addFloat("size", "Size", 10.0f, 3.0f, 28.0f, "px");
        addFloat("gap", "Gap", 4.0f, 0.0f, 14.0f, "px");
        addFloat("thickness", "Thickness", 2.0f, 1.0f, 5.0f, "px");
        addBool("outline", "Outline", true);
        addColor("color", "Color", {1.0f, 1.0f, 1.0f, 1.0f});
        addBool("hide_in_gui", "Hide In ClickGUI", true);
    }
};

class ScreenAspect : public Module {
public:
    std::string id() const override { return "screenaspect"; }
    std::string name() const override { return "Screen Aspect / Stretched Res"; }
    std::string description() const override { return "Vertical stretch preset for PvP preference, applied in the composite shader"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addFloat("vertical_scale", "Vertical Scale", 0.9f, 0.6f, 1.2f, "x"); }
    void onTick(float) override {
        float a = getFloat("vertical_scale", 1.0f);
        if (fabsf(a - 1.0f) > 0.001f) {
            g_postfx.aspect = a;
            g_rt.screenAspectScale.store(a);
        }
    }
};

class RawBrightnessOverride : public Module {
public:
    std::string id() const override { return "rawbrightness"; }
    std::string name() const override { return "Raw Brightness Override"; }
    std::string description() const override { return "Boosts the Android window brightness independently of in-game gamma"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addFloat("brightness", "Window Brightness", 1.0f, 0.05f, 1.0f); }
    void onTick(float) override { bridge::setWindowBrightness(getFloat("brightness", 1.0f)); }
    void onDisable() override { bridge::setWindowBrightness(-1.0f); }
};

// =============================================================================================
// Engine-gated visual modules. They are fully specified (settings, persistence, UI) and
// activate automatically once a matching signature exists in assets/signatures/signatures.json
// for the installed Minecraft version. Without one they never touch memory.
// =============================================================================================

class NoFog : public EngineModule {
public:
    std::string id() const override { return "nofog"; }
    std::string name() const override { return "No Fog / Custom Fog"; }
    std::string description() const override { return "Remove or restyle distance, blindness, water and lava fog"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("distance_fog", "Clear Distance Fog", true);
        addBool("water_fog", "Clear Water Fog", true);
        addBool("lava_fog", "Clear Lava Fog", true);
        addBool("blindness", "Clear Blindness / Darkness", true);
        addColor("color", "Custom Fog Color", {0.55f, 0.65f, 0.85f, 1.0f});
        addFloat("distance", "Fog Distance Multiplier", 1.0f, 0.1f, 4.0f, "x");
    }
};

class TimeChanger : public EngineModule {
public:
    std::string id() const override { return "timechanger"; }
    std::string name() const override { return "Time Changer"; }
    std::string description() const override { return "Client-side sky time lock (Day, Noon, Sunset, Midnight or custom tick)"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addEnum("time", "Time", 0, {"Day", "Noon", "Sunset", "Midnight", "Custom"});
        addInt("custom_tick", "Custom Tick", 6000, 0, 24000);
    }
};

class WeatherChanger : public EngineModule {
public:
    std::string id() const override { return "weatherchanger"; }
    std::string name() const override { return "Weather Changer"; }
    std::string description() const override { return "Client-side clear, rain or thunderstorm override"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addEnum("weather", "Weather", 0, {"Clear", "Rain", "Thunderstorm"}); }
};

class CustomSkyColor : public EngineModule {
public:
    std::string id() const override { return "customsky"; }
    std::string name() const override { return "Custom Sky Color"; }
    std::string description() const override { return "Tint the sky dome with a solid colour, gradient or chroma sweep"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("top", "Zenith Color", {0.10f, 0.16f, 0.42f, 1.0f});
        addColor("horizon", "Horizon Color", {0.85f, 0.45f, 0.65f, 1.0f});
        addInt("intensity", "Intensity", 70, 0, 100, "%");
        addBool("chroma", "Chroma Sky", false);
    }
};

class NoHurtCam : public EngineModule {
public:
    std::string id() const override { return "nohurtcam"; }
    std::string name() const override { return "No Hurt Cam"; }
    std::string description() const override { return "Disable or scale the camera shake when taking damage"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addInt("intensity", "Shake Intensity", 0, 0, 100, "%"); }
};

class HitColor : public EngineModule {
public:
    std::string id() const override { return "hitcolor"; }
    std::string name() const override { return "Hit Color / Hurt Overlay"; }
    std::string description() const override { return "Custom RGBA tint (or chroma) for the entity hurt flash"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("color", "Hit Color", {0.95f, 0.28f, 0.60f, 0.85f});
        addBool("chroma", "Chroma", false);
        addInt("duration", "Flash Duration", 10, 1, 30, "ticks");
    }
};

class BlockOutline : public EngineModule {
public:
    std::string id() const override { return "blockoutline"; }
    std::string name() const override { return "Block Outline"; }
    std::string description() const override { return "Custom colour, thickness and fill for the targeted block selection box"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("color", "Outline Color", {0.95f, 0.28f, 0.60f, 1.0f});
        addFloat("thickness", "Thickness", 2.0f, 1.0f, 6.0f, "px");
        addInt("fill", "Fill Opacity", 18, 0, 100, "%");
        addBool("chroma", "Chroma Outline", false);
    }
};

class LowFire : public EngineModule {
public:
    std::string id() const override { return "lowfire"; }
    std::string name() const override { return "Low Fire"; }
    std::string description() const override { return "Lower or hide the first-person burning overlay"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("y_offset", "Y Offset", -0.30f, -0.5f, 0.0f);
        addInt("opacity", "Opacity", 40, 0, 100, "%");
    }
};

class LowShield : public EngineModule {
public:
    std::string id() const override { return "lowshield"; }
    std::string name() const override { return "Low Shield / Small Held Items"; }
    std::string description() const override { return "Compact offsets for shields, swords, totems and food in first person"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("scale", "Scale", 0.75f, 0.3f, 1.0f);
        addFloat("x_offset", "X Offset", 0.0f, -0.5f, 0.5f);
        addFloat("y_offset", "Y Offset", -0.15f, -0.5f, 0.5f);
        addFloat("z_offset", "Z Offset", 0.0f, -0.5f, 0.5f);
    }
};

class GlintColorizer : public EngineModule {
public:
    std::string id() const override { return "glintcolorizer"; }
    std::string name() const override { return "Glint Colorizer"; }
    std::string description() const override { return "Customise the enchantment glint colour, speed and intensity"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("color", "Glint Color", {0.75f, 0.35f, 1.0f, 1.0f});
        addBool("chroma", "Chroma", true);
        addFloat("speed", "Speed", 1.0f, 0.1f, 4.0f, "x");
        addFloat("intensity", "Intensity", 0.8f, 0.1f, 2.0f);
    }
};

class ViewBobbing : public EngineModule {
public:
    std::string id() const override { return "viewbobbing"; }
    std::string name() const override { return "View Bobbing Control"; }
    std::string description() const override { return "Independent toggles and scale for hand bob and camera bob"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("hand_bob", "Hand Bob", true);
        addBool("camera_bob", "Camera Bob", false);
        addFloat("scale", "Bob Scale", 1.0f, 0.0f, 1.5f);
    }
};

class PaperDoll : public EngineModule {
public:
    std::string id() const override { return "paperdoll"; }
    std::string name() const override { return "Paper Doll / Mini Player"; }
    std::string description() const override { return "Persistent corner 3D player preview with position and scale control"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addEnum("corner", "Corner", 0, {"Top Left", "Top Right", "Bottom Left", "Bottom Right"});
        addFloat("scale", "Scale", 1.0f, 0.5f, 2.0f);
        addFloat("offset_x", "Offset X", 0.0f, -200.0f, 200.0f, "px");
        addFloat("offset_y", "Offset Y", 0.0f, -200.0f, 200.0f, "px");
    }
};

class HideOverlays : public EngineModule {
public:
    std::string id() const override { return "hideoverlays"; }
    std::string name() const override { return "Hide Vignette / Pumpkin"; }
    std::string description() const override { return "Remove the vanilla dark vignette, carved pumpkin blur and spyglass border"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("vignette", "Hide Vignette", true);
        addBool("pumpkin", "Hide Pumpkin Overlay", true);
        addBool("spyglass", "Hide Spyglass Overlay", true);
        addBool("portal", "No Portal Distortion", true);
    }
};

class NoPortalDistortion : public EngineModule {
public:
    std::string id() const override { return "noportaldistortion"; }
    std::string name() const override { return "No Portal Distortion"; }
    std::string description() const override { return "Remove the nausea / Nether portal swirl overlay"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override { addBool("nausea", "Remove Nausea Overlay", true); }
};

class ClearWater : public EngineModule {
public:
    std::string id() const override { return "clearwater"; }
    std::string name() const override { return "Clear Water & Glass"; }
    std::string description() const override { return "Boost underwater visibility and reduce opaque water and glass tint"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addInt("clarity", "Water Clarity", 75, 0, 100, "%");
        addBool("clear_glass", "Clear Glass", true);
    }
};

class DynamicFov : public EngineModule {
public:
    std::string id() const override { return "dynamicfov"; }
    std::string name() const override { return "Dynamic FOV Control"; }
    std::string description() const override { return "Disable sprint, speed, slowness and bow FOV changes individually"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("sprint", "Disable Sprint FOV", true);
        addBool("speed", "Disable Speed / Slowness FOV", true);
        addBool("bow", "Disable Bow FOV", true);
        addFloat("base_fov", "Base FOV", 70.0f, 30.0f, 110.0f, "deg");
    }
};

class ChunkBorders : public EngineModule {
public:
    std::string id() const override { return "chunkborders"; }
    std::string name() const override { return "Chunk Borders"; }
    std::string description() const override { return "Render 16x16 chunk grid lines around the player"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("color", "Line Color", {0.95f, 0.28f, 0.60f, 0.8f});
        addInt("radius", "Chunk Radius", 3, 1, 8, "chunks");
        addFloat("thickness", "Line Width", 1.5f, 1.0f, 4.0f, "px");
    }
};

class Hitboxes : public EngineModule {
public:
    std::string id() const override { return "hitboxes"; }
    std::string name() const override { return "Hitboxes"; }
    std::string description() const override { return "Entity bounding boxes (only enable where allowed by the server)"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addColor("color", "Box Color", {1.0f, 1.0f, 1.0f, 0.85f});
        addFloat("thickness", "Line Width", 1.5f, 1.0f, 4.0f, "px");
        addBool("players", "Players", true);
        addBool("mobs", "Mobs", true);
        addBool("items", "Items", false);
        addInt("range", "Range", 16, 4, 48, "blocks");
    }
};

class NametagEnhancer : public EngineModule {
public:
    std::string id() const override { return "nametag"; }
    std::string name() const override { return "Nametag Enhancer"; }
    std::string description() const override { return "Crisp background, scale, distance fade and health numbers on nametags"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("scale", "Scale", 1.0f, 0.5f, 2.5f);
        addInt("background", "Background Opacity", 35, 0, 100, "%");
        addFloat("fade_start", "Fade Start", 8.0f, 2.0f, 24.0f, "blocks");
        addFloat("fade_end", "Fade End", 20.0f, 4.0f, 48.0f, "blocks");
        addBool("health_numbers", "Show Health Numbers", true);
    }
};

class ParticleMultiplier : public EngineModule {
public:
    std::string id() const override { return "particlemultiplier"; }
    std::string name() const override { return "Particle Multiplier"; }
    std::string description() const override { return "Scale crit, hit and block-break particles from 0x to 5x"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("multiplier", "Multiplier", 1.5f, 0.0f, 5.0f, "x");
        addBool("only_combat", "Combat Particles Only", true);
    }
};

class MinimalParticles : public EngineModule {
public:
    std::string id() const override { return "minimalparticles"; }
    std::string name() const override { return "Minimal Particles"; }
    std::string description() const override { return "Strip rain splashes, smoke and ambient cave dust for clarity and FPS"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("rain_splash", "Rain Splashes", true);
        addBool("smoke", "Smoke", true);
        addBool("cave_dust", "Ambient Cave Dust", true);
    }
};

class ItemPhysics : public EngineModule {
public:
    std::string id() const override { return "itemphysics"; }
    std::string name() const override { return "Item Physics"; }
    std::string description() const override { return "Visual tuning for dropped-item rotation and flatness"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("rotation_speed", "Rotation Speed", 1.0f, 0.0f, 4.0f, "x");
        addFloat("flatness", "Flatness", 0.5f, 0.0f, 1.0f);
        addFloat("hover", "Hover Height", 0.12f, 0.0f, 0.5f, "blocks");
    }
};

class SmoothLighting : public EngineModule {
public:
    std::string id() const override { return "smoothlighting"; }
    std::string name() const override { return "Smooth Lighting Boost"; }
    std::string description() const override { return "Force smoother ambient occlusion interpolation"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("ao_strength", "AO Strength", 1.0f, 0.0f, 2.0f);
        addFloat("smoothness", "Smoothness", 1.0f, 0.0f, 1.0f);
    }
};

class ThirdPersonCamera : public EngineModule {
public:
    std::string id() const override { return "thirdpersoncamera"; }
    std::string name() const override { return "3rd-Person Camera Distance"; }
    std::string description() const override { return "Adjustable F5 camera distance with clipping control"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addFloat("distance", "Distance", 4.0f, 1.5f, 12.0f, "blocks");
        addBool("no_clip", "Prevent Clipping Into Blocks", true);
    }
};

class Freelook : public EngineModule {
public:
    std::string id() const override { return "freelook"; }
    std::string name() const override { return "Freelook (360 Perspective)"; }
    std::string description() const override { return "Detach the camera orbit from the player movement direction"; }
    Category category() const override { return Category::Visual; }
    void onRegister() override {
        addBool("invert_y", "Invert Y", false);
        addBool("smooth_return", "Smooth Return", true);
        addEnum("mode", "Activation", 0, {"Hold", "Toggle"});
    }
    bool hasAction() const override { return true; }
    void onAction() override { active_ = !active_; }
private:
    bool active_ = false;
};

} // namespace

void registerVisualModules(ModuleManager& m) {
    m.add(std::make_unique<Fullbright>());
    m.add(std::make_unique<MotionBlur>());
    m.add(std::make_unique<Bloom>());
    m.add(std::make_unique<ColorGrading>());
    m.add(std::make_unique<Sharpen>());
    m.add(std::make_unique<Vignette>());
    m.add(std::make_unique<ChromaticAberration>());
    m.add(std::make_unique<Zoom>());
    m.add(std::make_unique<Crosshair>());
    m.add(std::make_unique<ScreenAspect>());
    m.add(std::make_unique<RawBrightnessOverride>());
    // Engine-gated visual suite
    m.add(std::make_unique<NoFog>());
    m.add(std::make_unique<TimeChanger>());
    m.add(std::make_unique<WeatherChanger>());
    m.add(std::make_unique<CustomSkyColor>());
    m.add(std::make_unique<NoHurtCam>());
    m.add(std::make_unique<HitColor>());
    m.add(std::make_unique<BlockOutline>());
    m.add(std::make_unique<LowFire>());
    m.add(std::make_unique<LowShield>());
    m.add(std::make_unique<GlintColorizer>());
    m.add(std::make_unique<ViewBobbing>());
    m.add(std::make_unique<PaperDoll>());
    m.add(std::make_unique<HideOverlays>());
    m.add(std::make_unique<NoPortalDistortion>());
    m.add(std::make_unique<ClearWater>());
    m.add(std::make_unique<DynamicFov>());
    m.add(std::make_unique<ChunkBorders>());
    m.add(std::make_unique<Hitboxes>());
    m.add(std::make_unique<NametagEnhancer>());
    m.add(std::make_unique<ParticleMultiplier>());
    m.add(std::make_unique<MinimalParticles>());
    m.add(std::make_unique<ItemPhysics>());
    m.add(std::make_unique<SmoothLighting>());
    m.add(std::make_unique<ThirdPersonCamera>());
    m.add(std::make_unique<Freelook>());
}

} // namespace skynox
