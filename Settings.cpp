#include "Settings.hpp"
#include "App.hpp"
#include "Renderer.hpp"
#include "Lighting.hpp"
#include "Weather.hpp"
#include "PostProcess.hpp"
#include "Fireworks.hpp"
#include "SnowTracks.hpp"
#include "Waves.hpp"
#include "Atmosphere.hpp"
#include "Grass.hpp"
#include "Smoke.hpp"
#include "Birds.hpp"
#include "Sound.hpp"
#include "Traffic.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "UI.hpp"

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

const char* SETTINGS_FILE = "settings.ini";

struct BoolSetting { const char* name; bool* value; };
struct IntSetting { const char* name; int* value; };
struct FloatSetting { const char* name; float* value; };

// the quality preset is read first: the settings saved after it override what the preset sets
static const std::vector<BoolSetting>& boolSettings() {
    static const std::vector<BoolSetting> list = {
        { "panel", &showUI }, { "flat_shading", &flatShading }, { "day_cycle", &dayCycleRunning },
        { "fog", &fogEnabled }, { "lightning", &lightningEnabled },
        { "traffic", &trafficEnabled }, { "traffic_lights", &trafficLightsEnabled }, { "people", &pedestriansEnabled }, { "birds", &birdsEnabled },
        { "smoke", &smokeEnabled }, { "grass", &grassEnabled }, { "flowers", &flowersEnabled },
        { "collisions", &collisionsEnabled }, { "sound", &soundEnabled },
        { "shadows", &shadowsEnabled }, { "shadow_cascades", &showShadowMap }, { "ssao", &ssaoEnabled },
        { "bloom", &bloomEnabled }, { "god_rays", &godRaysEnabled }, { "light_beams", &lightBeamsEnabled },
        { "water_reflections", &reflectionsEnabled }, { "auto_exposure", &autoExposureEnabled },
        { "clouds", &cloudShadowsEnabled }, { "volumetric_clouds", &volumetricCloudsEnabled },
        { "antialiasing", &antialiasingEnabled },
        { "lens_flare", &lensFlareEnabled }, { "fxaa", &fxaaEnabled }, { "sharpen", &sharpenEnabled },
        { "leaves", &leavesEnabled }, { "soft_shadows", &softShadowsEnabled }, { "ssr", &ssrEnabled },
        { "mesh_culling", &meshCullingEnabled }, { "occlusion_culling", &occlusionCullingEnabled },
        { "shadow_cache", &shadowCacheEnabled }, { "instancing", &instancingEnabled },
        { "small_detail_lod", &smallDetailLodEnabled },
        { "taa", &taaEnabled }, { "motion_blur", &motionBlurEnabled }, { "parallax", &parallaxEnabled },
        { "fireworks", &fireworksEnabled },
        { "computed_sky", &proceduralSkyEnabled }, { "all_lamps", &clusteredLightsEnabled }, { "lamp_shadows", &lampShadowsEnabled }, { "translucency", &translucencyEnabled },
        { "triplanar", &triplanarEnabled }, { "specular_aa", &specularAAEnabled }, { "contact_shadows", &contactShadowsEnabled },
        { "gtao", &gtaoEnabled }, { "ssgi", &ssgiEnabled }, { "light_cones", &lightConesEnabled }, { "morning_mist", &groundFogEnabled },
        { "falling_leaves", &fallingLeavesEnabled }, { "planes", &airplanesEnabled }, { "traffic_by_hour", &trafficByHour },
        { "broken_lamp", &brokenLampEnabled }, { "waves", &wavesEnabled }, { "lens_dirt", &lensDirtEnabled }, { "vignette", &vignetteEnabled },
        { "chromatic_aberration", &chromaticAberrationEnabled }, { "moon_auto", &moonPhaseAuto }, { "snow_tracks", &snowTracksEnabled }, { "lens_rain", &lensRainEnabled }, { "window_rain", &windowRainEnabled },
        { "caustics", &causticsEnabled }, { "heat_haze", &heatHazeEnabled },
    };
    return list;
}

static const std::vector<IntSetting>& intSettings() {
    static const std::vector<IntSetting> list = { { "view_mode", &viewMode }, { "fog_mode", &fogMode }, { "color_grade", &colorGrade }, { "season", &season } };
    return list;
}

static const std::vector<FloatSetting>& floatSettings() {
    static const std::vector<FloatSetting> list = {
        { "time_of_day", &timeOfDay }, { "fog_density", &fogDensity }, { "winter_filter", &gloomFilter },
        { "wind_speed", &windSpeed }, { "wind_direction", &windDirection }, { "sharpness", &sharpness },
        { "day_cycle_speed", &dayCycleSpeed }, { "moon_phase", &moonPhase },
    };
    return list;
}

void saveSettings() {
    std::ofstream out(SETTINGS_FILE);
    if (!out) return;
    out << "# Graphics Processing scene: the panel's settings and the camera, saved on exit\n";
    out << "quality " << graphicsQuality << "\n";
    for (const BoolSetting& s : boolSettings()) out << s.name << " " << (*s.value ? 1 : 0) << "\n";
    for (const IntSetting& s : intSettings()) out << s.name << " " << *s.value << "\n";
    for (const FloatSetting& s : floatSettings()) out << s.name << " " << *s.value << "\n";
    out << "rain " << (rainEnabled ? 1 : 0) << "\n";
    out << "snow " << (snowEnabled ? 1 : 0) << "\n";
    glm::vec3 p = myCamera.getPosition();
    out << "camera " << p.x << " " << p.y << " " << p.z << " " << yaw << " " << pitch << "\n";
    for (int i = 0; i < BOOKMARKS; i++) {
        const CameraBookmark& b = bookmarks[i];
        if (b.set) out << "bookmark_" << (i + 1) << " " << b.position.x << " " << b.position.y << " " << b.position.z << " " << b.yaw << " " << b.pitch << "\n";
    }
}

void loadSettings() {
    std::ifstream in(SETTINGS_FILE);
    if (!in) return;   // the first run: the defaults
    std::map<std::string, std::string> values;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        values[line.substr(0, space)] = line.substr(space + 1);
    }
    auto read = [&](const char* name, auto& value) {
        auto it = values.find(name);
        if (it == values.end()) return false;
        std::istringstream s(it->second);
        return (bool)(s >> value);
    };

    bool msaaBefore = antialiasingEnabled;
    if (read("quality", graphicsQuality)) {
        applyGraphicsQuality();
        msaaBefore = antialiasingEnabled;
    }
    for (const BoolSetting& s : boolSettings()) {
        int v;
        if (read(s.name, v)) *s.value = v != 0;
    }
    for (const IntSetting& s : intSettings()) read(s.name, *s.value);
    for (const FloatSetting& s : floatSettings()) read(s.name, *s.value);
    int rain = 0, snow = 0;
    read("rain", rain);
    read("snow", snow);
    setRain(rain != 0);
    if (snow) setSnow(true);
    skipWeatherTransition();

    for (int i = 0; i < BOOKMARKS; i++) {
        std::string key = "bookmark_" + std::to_string(i + 1);
        std::istringstream b(values.count(key) ? values[key] : "");
        CameraBookmark& mark = bookmarks[i];
        if (b >> mark.position.x >> mark.position.y >> mark.position.z >> mark.yaw >> mark.pitch) mark.set = true;
    }
    std::istringstream camera(values.count("camera") ? values["camera"] : "");
    glm::vec3 p;
    float savedYaw, savedPitch;
    if (camera >> p.x >> p.y >> p.z >> savedYaw >> savedPitch) {
        yaw = savedYaw;
        pitch = savedPitch;
        myCamera.setPosition(p);
        myCamera.rotate(pitch, yaw);
        uploadView();
    }

    applyFog();
    applyViewMode();
    applyShadingMode();
    if (antialiasingEnabled != msaaBefore) createSceneFramebuffers(sceneWidth, sceneHeight);
}
