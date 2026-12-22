#include "UI.hpp"
#include "Compare.hpp"
#include "stb_image.h"
#include "Collision.hpp"
#include "Tour.hpp"
#include "Scene.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "Weather.hpp"
#include "Grass.hpp"
#include "Smoke.hpp"
#include "Fireworks.hpp"
#include "Benchmark.hpp"
#include "SnowTracks.hpp"
#include "Waves.hpp"
#include "Atmosphere.hpp"
#include "Birds.hpp"
#include "Sound.hpp"
#include "PostProcess.hpp"
#include "Profiler.hpp"
#include "Screenshot.hpp"
#include "Controls.hpp"
#include "imgui/imgui.h"
#include <cstdint>
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"

bool showUI = true;

static GLuint loadingTexture = 0;
static float loadingAspect = 16.0f / 9.0f;
static double loadingStart = 0.0;

void initUI() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;   // don't write imgui.ini next to the exe
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(myWindow.getWindow(), true);
    ImGui_ImplOpenGL3_Init("#version 410");
    loadingStart = glfwGetTime();
    // the loading screen's picture (the palace at night)
    int w, h, channels;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* pixels = stbi_load("models/loading.jpg", &w, &h, &channels, 4);
    if (pixels) {
        glGenTextures(1, &loadingTexture);
        glBindTexture(GL_TEXTURE_2D, loadingTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);
        loadingAspect = (float)w / (float)h;
        stbi_image_free(pixels);
    }
}

static void keyRow(const char* keys, const char* action) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn(); ImGui::TextUnformatted(keys);
    ImGui::TableNextColumn(); ImGui::TextUnformatted(action);
}

// the sections of the control panel, top to bottom
static void uiGraphics() {
    ImGui::SeparatorText("Graphics");
    bool quality = false;
    quality |= ImGui::RadioButton("Low", &graphicsQuality, QUALITY_LOW);
    ImGui::SameLine();
    quality |= ImGui::RadioButton("Medium", &graphicsQuality, QUALITY_MEDIUM);
    ImGui::SameLine();
    quality |= ImGui::RadioButton("High", &graphicsQuality, QUALITY_HIGH);
    if (quality) applyGraphicsQuality();

    ImGui::SeparatorText("View mode");
    bool changed = false;
    changed |= ImGui::RadioButton("Solid", &viewMode, VIEW_SOLID);
    ImGui::SameLine();
    changed |= ImGui::RadioButton("Wireframe", &viewMode, VIEW_WIREFRAME);
    ImGui::SameLine();
    changed |= ImGui::RadioButton("Points", &viewMode, VIEW_POINTS);
    if (changed) applyViewMode();
    if (ImGui::Checkbox("Flat shading", &flatShading)) applyShadingMode();
}

static void uiTimeOfDay() {
    ImGui::SeparatorText("Time of day");
    int hours = (int)timeOfDay, minutes = (int)((timeOfDay - hours) * 60.0f);
    char clock[8];
    snprintf(clock, sizeof(clock), "%02d:%02d", hours, minutes);
    ImGui::SliderFloat("Time", &timeOfDay, 0.0f, 23.99f, clock);
    ImGui::Checkbox("Day cycle", &dayCycleRunning);
    ImGui::SameLine();
    if (ImGui::Button("Time-lapse")) {   // a whole day in under a minute: the lights of the town come on one by one
        dayCycleRunning = true;
        dayCycleSpeed = 0.5f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Normal")) dayCycleSpeed = DEFAULT_DAY_CYCLE_SPEED;
    dayCycleSpeed = glm::clamp(dayCycleSpeed, 0.02f, 2.0f);   // also a value from settings.ini
    float dayMinutes = 24.0f / dayCycleSpeed / 60.0f;
    char speedLabel[48];
    if (dayMinutes < 1.0f) snprintf(speedLabel, sizeof(speedLabel), "a day in %.0f s", dayMinutes * 60.0f);
    else snprintf(speedLabel, sizeof(speedLabel), "a day in %.1f min", dayMinutes);
    ImGui::SliderFloat("Speed", &dayCycleSpeed, 0.02f, 2.0f, speedLabel, ImGuiSliderFlags_Logarithmic);
    const char* phaseName = moonPhase < 0.03f || moonPhase > 0.97f ? "new moon" : moonPhase < 0.22f ? "waxing crescent"
                          : moonPhase < 0.28f ? "first quarter" : moonPhase < 0.47f ? "waxing gibbous"
                          : moonPhase < 0.53f ? "full moon" : moonPhase < 0.72f ? "waning gibbous"
                          : moonPhase < 0.78f ? "last quarter" : "waning crescent";
    static const char* SEASON_NAMES[SEASONS] = { "Spring", "Summer", "Autumn", "Winter" };
    ImGui::SetNextItemWidth(120.0f);
    ImGui::Combo("Season", &season, SEASON_NAMES, SEASONS);
    ImGui::SetNextItemWidth(160.0f);
    ImGui::SliderFloat("Moon", &moonPhase, 0.0f, 0.999f, phaseName);
    ImGui::SameLine();
    ImGui::Checkbox("a day each cycle", &moonPhaseAuto);
}

static void uiWeather() {
    ImGui::SeparatorText("Weather");
    if (ImGui::Checkbox("Fog", &fogEnabled)) applyFog();
    ImGui::SameLine();
    bool rain = rainEnabled, snow = snowEnabled;
    if (ImGui::Checkbox("Rain", &rain)) setRain(rain);
    ImGui::SameLine();
    if (ImGui::Checkbox("Snow", &snow)) setSnow(snow);
    ImGui::SameLine();
    ImGui::Checkbox("Lightning", &lightningEnabled);
    ImGui::Checkbox("Tracks in the snow", &snowTracksEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Drops on the lens", &lensRainEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("On the windows", &windowRainEnabled);
    if (ImGui::SliderFloat("Fog density", &fogDensity, 0.0003f, 0.008f, "%.4f", ImGuiSliderFlags_Logarithmic)) {
        fogEnabled = true;
        applyFog();
    }
    bool fogModeChanged = ImGui::RadioButton("Linear", &fogMode, FOG_LINEAR);
    ImGui::SameLine();
    fogModeChanged |= ImGui::RadioButton("Exp", &fogMode, FOG_EXP);
    ImGui::SameLine();
    fogModeChanged |= ImGui::RadioButton("Exp2", &fogMode, FOG_EXP2);
    if (fogModeChanged) applyFog();
    ImGui::SliderFloat("Winter filter", &gloomFilter, 0.0f, 1.0f, "%.2f");
    static bool winter = false;
    static float fogBefore = fogDensity;
    if (ImGui::Checkbox("Russian winter", &winter)) {
        if (winter) {
            fogBefore = fogDensity;
            fogDensity = 0.005f;
            fogEnabled = true;
            gloomFilter = 1.0f;
        }
        else {
            fogDensity = fogBefore;
            gloomFilter = 0.0f;
        }
        setSnow(winter);
        applyFog();
    }
    ImGui::SliderFloat("Wind", &windSpeed, 0.0f, 20.0f, "%.0f m/s");
    ImGui::Checkbox("Morning mist", &groundFogEnabled);
}

static void uiScene() {
    ImGui::SeparatorText("Scene");
    ImGui::Checkbox("Traffic", &trafficEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Traffic lights", &trafficLightsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("People", &pedestriansEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Birds", &birdsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Smoke", &smokeEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Fireworks", &fireworksEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Grass", &grassEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Leaves", &leavesEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Falling leaves (autumn)", &fallingLeavesEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Flowers", &flowersEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Collisions", &collisionsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Sound", &soundEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Planes", &airplanesEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Traffic by the hour", &trafficByHour);
    ImGui::SameLine();
    ImGui::Checkbox("A broken lamp", &brokenLampEnabled);
}

static void uiCompare() {
    ImGui::SeparatorText("Split screen");
    ImGui::Checkbox("Compare", &compareActive);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.0f);
    static const char* names[64];
    for (int i = 0; i < COMPARE_ITEM_COUNT && i < 64; i++) names[i] = COMPARE_ITEMS[i].name;
    ImGui::Combo("effect", &compareItem, names, glm::min(COMPARE_ITEM_COUNT, 64));
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("line", &compareSplit, 0.05f, 0.95f, "%.2f");
    if (compareActive) ImGui::TextDisabled("left: on, right: off (the frame is drawn twice)");
}

static void uiEffects() {
    ImGui::SeparatorText("Lighting and materials");
    ImGui::Checkbox("Computed sky", &proceduralSkyEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("All street lamps", &clusteredLightsEnabled);
    ImGui::Checkbox("Street lamp shadows", &lampShadowsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Leaves backlit", &translucencyEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Caustics", &causticsEnabled);
    ImGui::Checkbox("Parallax", &parallaxEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Triplanar cliffs", &triplanarEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Specular AA", &specularAAEnabled);

    ImGui::SeparatorText("Shadows and occlusion");
    ImGui::Checkbox("Shadows", &shadowsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Soft shadows", &softShadowsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Contact shadows", &contactShadowsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Shadow cascades", &showShadowMap);
    ImGui::Checkbox("Ambient occlusion", &ssaoEnabled);
    if (ssaoEnabled) {
        ImGui::SameLine();
        ImGui::Checkbox("GTAO", &gtaoEnabled);
    }
    ImGui::Checkbox("SSGI (bounced light)", &ssgiEnabled);

    ImGui::SeparatorText("Sky and water");
    ImGui::Checkbox("Clouds", &cloudShadowsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Volumetric", &volumetricCloudsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("God rays", &godRaysEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Light beams", &lightBeamsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Light cones", &lightConesEnabled);
    ImGui::Checkbox("Water reflections", &reflectionsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("SSR", &ssrEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Waves", &wavesEnabled);

    ImGui::SeparatorText("Camera and lens");
    ImGui::Checkbox("Bloom", &bloomEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Lens dirt", &lensDirtEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Lens flare", &lensFlareEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Auto exposure", &autoExposureEnabled);
    ImGui::Checkbox("Motion blur", &motionBlurEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Vignette", &vignetteEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Heat haze", &heatHazeEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Chromatic aberration", &chromaticAberrationEnabled);
    ImGui::Checkbox("Depth of field", &depthOfFieldEnabled);
    if (depthOfFieldEnabled) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        ImGui::SliderFloat("Blur", &aperture, 0.1f, 8.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
    }
    ImGui::SetNextItemWidth(120.0f);
    ImGui::Combo("Color grade", &colorGrade, COLOR_GRADE_NAMES, COLOR_GRADES);

    ImGui::SeparatorText("Antialiasing");
    if (ImGui::Checkbox("MSAA 4x", &antialiasingEnabled)) {
        createSceneFramebuffers(sceneWidth, sceneHeight);
    }
    ImGui::SameLine();
    ImGui::Checkbox("TAA", &taaEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("FXAA", &fxaaEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Sharpen", &sharpenEnabled);
    if (sharpenEnabled) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        ImGui::SliderFloat("##sharpness", &sharpness, 0.0f, 1.0f, "%.2f");
    }
    ImGui::Separator();
    ImGui::SetNextItemWidth(170.0f);
    ImGui::Combo("Debug view (F3)", &debugView, DEBUG_VIEW_NAMES, DEBUG_VIEWS);
    if (ImGui::Button("Photo mode (F4)")) togglePhotoMode();
    ImGui::SameLine();
    if (ImGui::Button("Reload shaders (F5)")) {
        int failed = gps::Shader::reloadAll();
        forgetSentUniforms();
        invalidateShadowCache();
        showNotice(failed ? std::to_string(failed) + " shader(s) failed to compile: kept the old ones" : std::string("Shaders reloaded"));
    }
}

static void uiBookmarks() {
    ImGui::SeparatorText("Camera bookmarks (Ctrl + 1..9 keep, Shift + 1..9 go)");
    for (int i = 0; i < BOOKMARKS; i++) {
        ImGui::PushID(i);
        if (i % 3 != 0) ImGui::SameLine();
        if (bookmarks[i].set) {
            if (ImGui::Button((std::to_string(i + 1) + " Go").c_str(), ImVec2(60.0f, 0.0f))) goToBookmark(i);
        } else {
            ImGui::BeginDisabled();
            ImGui::Button((std::to_string(i + 1) + " -").c_str(), ImVec2(60.0f, 0.0f));
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep", ImVec2(50.0f, 0.0f))) saveBookmark(i);
        ImGui::PopID();
    }
}

static void uiTours() {
    ImGui::Separator();
    if (tourActive) {
        ImGui::ProgressBar(tourTime / tourLength(), ImVec2(200.0f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("Stop tour")) stopTour();
    }
    else {
        static int chosenTour = TOUR_TOWN;
        ImGui::SetNextItemWidth(170.0f);
        ImGui::Combo("##tour", &chosenTour, TOUR_NAMES, TOUR_KINDS);
        ImGui::SameLine();
        if (ImGui::Button("Start tour")) startTour(chosenTour);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset building")) resetTelefoane();
}

static void uiKeyMap() {
    {
        if (ImGui::BeginTable("keymap", 2, ImGuiTableFlags_SizingFixedFit)) {
            keyRow("W A S D", "Move camera");
            keyRow("Shift", "Move faster");
            keyRow("Mouse", "Look around");
            keyRow("M", "Free / capture cursor (map clicks)");
            keyRow("1 / 2 / 3", "Solid / wireframe / points");
            keyRow("4", "Smooth / flat shading");
            keyRow("Arrows", "Move building");
            keyRow(", / .", "Rotate building");
            keyRow("Z / X", "Scale building down / up");
            keyRow("R", "Reset building");
            keyRow("N", "Jump to day / night");
            keyRow("L", "Day cycle on / off");
            keyRow("F", "Fog on / off");
            keyRow("P", "Rain on / off");
            keyRow("K", "Snow on / off");
            keyRow("C", "Collisions on / off");
            keyRow("O", "Shadows on / off");
            keyRow("G", "Graphics: high / medium / low");
            keyRow("F11", "Full screen / window");
            keyRow("F2", "Screenshot (screenshots/)");
            keyRow("F3", "Debug view (normals, depth, cascades...)");
            keyRow("F4", "Photo mode (- / = blur)");
            keyRow("F5", "Reload the shaders");
            keyRow("Tab", "Map");
            keyRow("B", "Antialiasing on / off");
            keyRow("V", "Traffic on / off");
            keyRow("T", "Start / stop camera tour");
            keyRow("Y", "Start / stop landmarks tour");
            keyRow("U", "Start / stop the flight north - south");
            keyRow("I", "Start / stop the flight east - west");
            keyRow("Ctrl / Shift + 1..9", "Keep a camera bookmark / go to it");
            keyRow("H", "Hide / show the info overlay");
            keyRow("Esc", "Menu: options, keys");
            keyRow("Q", "Quit");
            ImGui::EndTable();
        }
    }
}

// what makes the frame cheaper; the profiler below shows what each one saves
static void uiPerformance() {
    ImGui::SeparatorText("Performance");
    ImGui::Checkbox("Mesh culling", &meshCullingEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Occlusion culling", &occlusionCullingEnabled);
    ImGui::SameLine();
    if (ImGui::Checkbox("Shadow cache", &shadowCacheEnabled)) invalidateShadowCache();
    ImGui::Checkbox("Instancing", &instancingEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Small detail LOD", &smallDetailLodEnabled);
}

// the minimap (Tab): the world from above, north up; the camera as a red dot with its direction; a click
// takes the camera there, at the same height above the ground
static void uiMinimap() {
    if (!minimapVisible || !minimapTexture || photoMode) return;
    ImGuiIO& io = ImGui::GetIO();
    float size = glm::min(io.DisplaySize.y * 0.6f, 520.0f);
    float W = WORLD_HALF_SIZE;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - size - 30.0f, 20.0f), ImGuiCond_Always);
    ImGui::Begin("Map (Tab)", &minimapVisible, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Image((ImTextureID)(intptr_t)minimapTexture, ImVec2(size, size), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0)) {
        ImVec2 m = ImGui::GetMousePos();
        float x = (m.x - origin.x) / size * 2.0f * W - W;
        float z = (m.y - origin.y) / size * 2.0f * W - W;
        glm::vec3 camera = cameraPosition();
        float above = glm::max(camera.y - groundHeight(camera.x, camera.z), 2.0f);
        if (tourActive) stopTour();
        myCamera.setPosition(glm::vec3(x, groundHeight(x, z) + above, z));
        uploadView();
    }
    glm::vec3 camera = cameraPosition();
    glm::vec3 front = myCamera.getFrontDirection();
    ImVec2 dot(origin.x + (camera.x + W) / (2.0f * W) * size, origin.y + (camera.z + W) / (2.0f * W) * size);
    glm::vec2 look = glm::length(glm::vec2(front.x, front.z)) > 1e-3f ? glm::normalize(glm::vec2(front.x, front.z)) : glm::vec2(0.0f, -1.0f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddLine(dot, ImVec2(dot.x + look.x * 16.0f, dot.y + look.y * 16.0f), IM_COL32(255, 255, 255, 255), 2.0f);
    draw->AddCircleFilled(dot, 5.0f, IM_COL32(230, 40, 30, 255));
    ImGui::TextUnformatted("Click to go there (M frees the mouse)");
    ImGui::End();
}

static std::string noticeText;
static double noticeTime = -100.0;

void showNotice(const std::string& text) {
    noticeText = text;
    noticeTime = glfwGetTime();
}

// GPU time per pass, measured only while this section is open
static void uiProfiler() {
    profilerEnabled = ImGui::CollapsingHeader("Profiler");
    if (!profilerEnabled) return;
    ImGui::Text("GPU %.2f ms   CPU %.2f ms   draw calls %d", gpuFrameMs, cpuFrameMs, drawCallsLastFrame);
    if (occlusionCullingEnabled) ImGui::Text("Hidden tiles: %d of %d in view", occludedTiles, testedTiles);
    if (ImGui::BeginTable("profiler", 2, ImGuiTableFlags_SizingFixedFit)) {
        float scale = glm::max(gpuFrameMs, 1.0f);
        for (int p = 0; p < GPU_PASS_COUNT; p++) {
            if (gpuPassMs[p] < 0.005f) continue;   // the passes that are switched off
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(GPU_PASS_NAMES[p]);
            ImGui::TableNextColumn();
            char label[16];
            snprintf(label, sizeof(label), "%.2f ms", gpuPassMs[p]);
            ImGui::ProgressBar(gpuPassMs[p] / scale, ImVec2(160.0f, 0.0f), label);
        }
        ImGui::EndTable();
    }
}

// the shadow cascades
static void uiShadowCascades() {
    ImGuiIO& io = ImGui::GetIO();
    const float size = 180.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 10.0f, io.DisplaySize.y - 10.0f), ImGuiCond_Always,
        ImVec2(1.0f, 1.0f));
    ImGui::Begin("Shadow cascades (view from the light)", &showShadowMap,
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    for (int i = 0; i < SHADOW_CASCADES; i++) {
        if (i > 0) ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("%.0f - %.0f m", CASCADE_SPLITS[i], CASCADE_SPLITS[i + 1]);
        ImGui::Image((ImTextureID)shadowPreviewTexture[i], ImVec2(size, size), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        ImGui::EndGroup();
    }
    ImGui::End();
}

// the menu (Esc): resume, the settings in tabs, the keys, quit. The scene goes on behind it
bool menuOpen = false;
int menuPage = 0;   // 0 main, 1 options, 2 keys
static int cursorBeforeMenu = GLFW_CURSOR_DISABLED;

void toggleMenu() {
    GLFWwindow* window = myWindow.getWindow();
    menuOpen = !menuOpen;
    if (menuOpen) {
        menuPage = 0;
        cursorBeforeMenu = glfwGetInputMode(window, GLFW_CURSOR);
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        for (int k = 0; k < 1024; k++) pressedKeys[k] = false;   // W held when Esc was pressed: don't keep walking
    } else {
        glfwSetInputMode(window, GLFW_CURSOR, cursorBeforeMenu);
        firstMouse = true;
    }
}

static bool menuButton(const char* label) {
    return ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x, 0.0f));
}

static void uiMenu() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, IM_COL32(0, 0, 0, 110));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;
    if (menuPage == 0) {
        ImGui::SetNextWindowSize(ImVec2(300.0f, 0.0f));
        ImGui::Begin("Menu", nullptr, flags | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::SetWindowFontScale(1.4f);
        ImGui::TextUnformatted("Soviet Town");
        ImGui::Separator();
        if (menuButton("Resume")) toggleMenu();
        if (menuButton("Options")) menuPage = 1;
        if (menuButton("Keys")) menuPage = 2;
        if (benchmarkRunning) {
            if (menuButton("Stop benchmark")) { stopTour(); toggleMenu(); }
        } else if (menuButton("Benchmark")) {
            toggleMenu();
            startBenchmark();
        }
        if (menuButton("Quit")) glfwSetWindowShouldClose(myWindow.getWindow(), GL_TRUE);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::End();
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(glm::min(620.0f, io.DisplaySize.x - 40.0f), glm::min(560.0f, io.DisplaySize.y - 40.0f)));
    ImGui::Begin(menuPage == 1 ? "Options" : "Keys", nullptr, flags);
    if (ImGui::Button("< Back") ) menuPage = 0;
    ImGui::SameLine();
    ImGui::TextDisabled("Esc: back to the scene");
    ImGui::Separator();
    if (menuPage == 1 && ImGui::BeginTabBar("options")) {
        if (ImGui::BeginTabItem("Graphics")) {
            ImGui::BeginChild("g");
            uiGraphics();
            uiCompare();
            uiEffects();
            uiPerformance();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Time and weather")) {
            ImGui::BeginChild("t");
            uiTimeOfDay();
            uiWeather();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Scene")) {
            ImGui::BeginChild("s");
            uiScene();
            uiTours();
            uiBookmarks();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (menuPage == 2) {
        ImGui::BeginChild("k");
        uiKeyMap();
        ImGui::EndChild();
    }
    ImGui::End();
}

void renderUI() {
    ImGuiIO& io = ImGui::GetIO();
    bool cursorFree = glfwGetInputMode(myWindow.getWindow(), GLFW_CURSOR) == GLFW_CURSOR_NORMAL;
    if (cursorFree) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouse;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    drawCompareOverlay();

    if (!showUI && !benchmarkRunning) profilerEnabled = false;
    if (showUI && !menuOpen) {   // a small overlay: the settings are in the menu (Esc)
        ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.6f);
        ImGui::Begin("Info", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        int hours = (int)timeOfDay, minutes = (int)((timeOfDay - hours) * 60.0f);
        ImGui::Text("FPS %.0f   %02d:%02d", io.Framerate, hours, minutes);
        if (tourActive) ImGui::ProgressBar(tourTime / tourLength(), ImVec2(200.0f, 0.0f), TOUR_NAMES[tourKind]);
        uiProfiler();
        ImGui::TextDisabled("Esc: menu   H: hide");
        ImGui::End();
    }
    if (showShadowMap && shadowsEnabled && !menuOpen) uiShadowCascades();
    if (menuOpen) uiMenu();
    if (benchmarkResult.ready && !menuOpen) {   // the benchmark's result, until closed
        const BenchmarkResult& r = benchmarkResult;
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        bool open = true;
        ImGui::Begin("Benchmark", &open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
        ImGui::Text("%d frames in %.1f s", r.frames, r.seconds);
        ImGui::Text("Average  %.1f FPS  (%.2f ms)", r.averageFps, r.averageMs);
        ImGui::Text("1%% low   %.1f FPS", r.lowFps);
        ImGui::Text("Slowest  %.1f ms", r.worstMs);
        ImGui::TextDisabled("%s", r.summary.c_str());
        if (ImGui::BeginTable("passes", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (int p = 0; p < GPU_PASS_COUNT; p++) {
                if (r.passMs[p] < 0.005f) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(GPU_PASS_NAMES[p]);
                ImGui::TableNextColumn(); ImGui::Text("%.2f ms", r.passMs[p]);
            }
            ImGui::EndTable();
        }
        ImGui::TextDisabled("Added to benchmark.txt");
        ImGui::End();
        if (!open) benchmarkResult.ready = false;
    }
    uiMinimap();
    if (lastScreenshotTime > noticeTime) showNotice("Saved " + lastScreenshot);
    if (photoMode && glfwGetTime() - noticeTime > 2.5) {
        noticeText = "Photo mode: F2 screenshot, - / = blur, F4 back";
        noticeTime = glfwGetTime() - 2.4;   // stays: renewed every frame, fades never
    }
    if (glfwGetTime() - noticeTime < 2.5) {   // a short note at the bottom
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - 20.0f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.7f);
        ImGui::Begin("notice", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::TextUnformatted(noticeText.c_str());
        ImGui::End();
    }

    ImGui::Render();
    glDisable(GL_FRAMEBUFFER_SRGB);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glEnable(GL_FRAMEBUFFER_SRGB);
}

void showLoading(float progress, const char* what) {
    int width, height;
    glfwGetFramebufferSize(myWindow.getWindow(), &width, &height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.008f, 0.008f, 0.01f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    if (loadingTexture != 0) {   // the picture fills the window (cut, not stretched), darkened
        float sw = io.DisplaySize.x, sh = io.DisplaySize.y;
        float w = glm::max(sw, sh * loadingAspect), h = w / loadingAspect;
        ImVec2 a((sw - w) * 0.5f, (sh - h) * 0.5f), b(a.x + w, a.y + h);
        ImDrawList* back = ImGui::GetBackgroundDrawList();
        back->AddImage((ImTextureID)(intptr_t)loadingTexture, a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(150, 150, 150, 255));
        back->AddRectFilledMultiColor(ImVec2(0, sh * 0.55f), ImVec2(sw, sh), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                      IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 200));
    }
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.82f), ImGuiCond_Always,
        ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f));
    ImGui::Begin("Loading", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs);
    ImGui::SetWindowFontScale(1.4f);
    ImGui::Text("Soviet Town");
    ImGui::SetWindowFontScale(1.0f);
    char percent[16];
    snprintf(percent, sizeof(percent), "%d%%", (int)(progress * 100.0f + 0.5f));
    ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f), percent);
    ImGui::TextDisabled("%s", what);
    ImGui::SameLine(ImGui::GetWindowWidth() - 60.0f);
    ImGui::TextDisabled("%.1f s", glfwGetTime() - loadingStart);
    ImGui::End();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(myWindow.getWindow());
    glfwPollEvents();
}

void shutdownUI() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}
