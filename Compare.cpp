#include "Compare.hpp"
#include "App.hpp"
#include "Renderer.hpp"
#include "Lighting.hpp"
#include "PostProcess.hpp"
#include "Weather.hpp"
#include "Waves.hpp"
#include "Grass.hpp"
#include "Atmosphere.hpp"
#include "Profiler.hpp"
#include "imgui/imgui.h"
#include <cstdio>

// only effects read again each frame (no setup to redo when they change)
const CompareItem COMPARE_ITEMS[] = {
    { "Shadows", &shadowsEnabled }, { "Soft shadows", &softShadowsEnabled }, { "Contact shadows", &contactShadowsEnabled },
    { "Street lamp shadows", &lampShadowsEnabled }, { "Ambient occlusion", &ssaoEnabled }, { "GTAO (vs SSAO)", &gtaoEnabled },
    { "SSGI", &ssgiEnabled }, { "SSR", &ssrEnabled }, { "Water reflections", &reflectionsEnabled },
    { "Parallax", &parallaxEnabled }, { "Triplanar cliffs", &triplanarEnabled }, { "Specular AA", &specularAAEnabled },
    { "Leaves backlit", &translucencyEnabled }, { "Caustics", &causticsEnabled }, { "All street lamps", &clusteredLightsEnabled },
    { "Computed sky", &proceduralSkyEnabled }, { "Volumetric clouds", &volumetricCloudsEnabled },
    { "Cloud shadows", &cloudShadowsEnabled }, { "Morning mist", &groundFogEnabled }, { "God rays", &godRaysEnabled },
    { "Light beams", &lightBeamsEnabled }, { "Light cones", &lightConesEnabled }, { "Bloom", &bloomEnabled },
    { "Lens flare", &lensFlareEnabled }, { "Lens dirt", &lensDirtEnabled }, { "Auto exposure", &autoExposureEnabled },
    { "Vignette", &vignetteEnabled }, { "Chromatic aberration", &chromaticAberrationEnabled },
    { "Heat haze", &heatHazeEnabled }, { "Waves", &wavesEnabled }, { "Grass", &grassEnabled },
    { "TAA", &taaEnabled }, { "FXAA", &fxaaEnabled }, { "Sharpen", &sharpenEnabled },
};
const int COMPARE_ITEM_COUNT = sizeof(COMPARE_ITEMS) / sizeof(COMPARE_ITEMS[0]);
bool compareActive = false;
int compareItem = 6;   // SSGI
float compareSplit = 0.5f;

static GLuint compareFBO = 0, compareTexture = 0;
static int compareWidth = 0, compareHeight = 0;

static void ensureTarget(int width, int height) {
    if (compareFBO != 0 && width == compareWidth && height == compareHeight) return;
    if (compareFBO != 0) {
        glDeleteFramebuffers(1, &compareFBO);
        glDeleteTextures(1, &compareTexture);
    }
    glGenTextures(1, &compareTexture);
    glBindTexture(GL_TEXTURE_2D, compareTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &compareFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, compareFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, compareTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    compareWidth = width;
    compareHeight = height;
}

void renderCompared() {
    int width, height;
    glfwGetFramebufferSize(myWindow.getWindow(), &width, &height);
    if (width <= 0 || height <= 0) return;
    ensureTarget(width, height);
    bool* flag = COMPARE_ITEMS[glm::clamp(compareItem, 0, COMPARE_ITEM_COUNT - 1)].flag;
    bool saved = *flag;
    bool savedMotionBlur = motionBlurEnabled;
    motionBlurEnabled = false;   // the second picture would have no motion: none in either

    // the left: with the effect
    *flag = true;
    useTemporalHistory(0);
    renderFrame();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, compareFBO);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    // the right: without it (and not timed again)
    *flag = false;
    useTemporalHistory(1);
    taaHistoryHold = flag == &taaEnabled;
    profilerPaused = true;
    renderFrame();
    profilerPaused = false;
    taaHistoryHold = false;
    useTemporalHistory(0);

    // the left part of the first picture over the second
    int split = (int)(compareSplit * width);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, compareFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, split, height, 0, 0, split, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_SCISSOR_TEST);   // the line itself in the picture (the screenshots have it too)
    glScissor(glm::max(split - 1, 0), 0, 2, height);
    glClearColor(0.9f, 0.9f, 0.9f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    *flag = saved;
    motionBlurEnabled = savedMotionBlur;
}

void drawCompareOverlay() {
    if (!compareActive) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    float x = compareSplit * io.DisplaySize.x;
    const char* name = COMPARE_ITEMS[glm::clamp(compareItem, 0, COMPARE_ITEM_COUNT - 1)].name;
    char on[96], off[96];
    snprintf(on, sizeof(on), "%s: on", name);
    snprintf(off, sizeof(off), "%s: off", name);
    ImVec2 onSize = ImGui::CalcTextSize(on);
    draw->AddRectFilled(ImVec2(x - onSize.x - 22.0f, 12.0f), ImVec2(x - 6.0f, 18.0f + onSize.y + 6.0f), IM_COL32(0, 0, 0, 150), 4.0f);
    draw->AddText(ImVec2(x - onSize.x - 14.0f, 15.0f), IM_COL32(255, 255, 255, 255), on);
    ImVec2 offSize = ImGui::CalcTextSize(off);
    draw->AddRectFilled(ImVec2(x + 6.0f, 12.0f), ImVec2(x + offSize.x + 22.0f, 18.0f + offSize.y + 6.0f), IM_COL32(0, 0, 0, 150), 4.0f);
    draw->AddText(ImVec2(x + 14.0f, 15.0f), IM_COL32(255, 255, 255, 255), off);
}
