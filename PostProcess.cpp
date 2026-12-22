#include "PostProcess.hpp"
#include "Controls.hpp"
#include "Scene.hpp"
#include "Smoke.hpp"
#include "Renderer.hpp"
#include "Lighting.hpp"
#include "Weather.hpp"
#include "Tour.hpp"
#include "Profiler.hpp"

#include <random>
#include <cmath>

bool bloomEnabled = true, godRaysEnabled = true, ssaoEnabled = true, lightBeamsEnabled = true, autoExposureEnabled = true;
gps::Shader bloomShader, godRaysShader, ssaoShader, volumetricShader, exposureShader;
GLuint volumetricFBO[2] = { 0, 0 }, volumetricTexture[2] = { 0, 0 };
GLuint luminanceFBO = 0, luminanceTexture = 0;
GLuint adaptedFBO[2] = { 0, 0 }, adaptedTexture[2] = { 0, 0 };
int adaptedCurrent = 0;
bool exposureSnap = true;
float gloomFilter = 0.0f;
bool lightBeamsDrawn = false;
bool lightConesEnabled = true;
GLuint bloomFBO[2] = { 0, 0 }, bloomTexture[2] = { 0, 0 };
GLuint godRaysFBO = 0, godRaysTexture = 0;
GLuint ssaoFBO[2] = { 0, 0 }, ssaoTexture[2] = { 0, 0 };
GLuint ssgiFBO[2] = { 0, 0 }, ssgiTexture[2] = { 0, 0 };
gps::Shader ssgiShader;
bool ssgiEnabled = true;
std::vector<glm::vec3> ssaoKernel;

// temporal antialiasing and motion blur: full resolution, in HDR, before the tone mapping
bool taaEnabled = true, motionBlurEnabled = true;
bool gtaoEnabled = true;
gps::Shader taaShader, motionBlurShader;
static GLuint taaFBOs[4] = { 0, 0, 0, 0 }, taaTextures[4] = { 0, 0, 0, 0 }, blurFBO = 0, blurTexture = 0;
static GLuint* taaFBO = taaFBOs;          // the history in use: the first pair, or (comparing) the second
static GLuint* taaTexture = taaTextures;
static int taaCurrent = 0;
static bool taaHistoryValid = false, previousValid = false;
static glm::mat4 previousViewProj(1.0f);

// two histories for the split screen (Compare.cpp): each half goes on from its own last frame
struct TemporalState { int current; bool historyValid, previousValid; glm::mat4 previousViewProj; };
static TemporalState temporalStates[2] = { { 0, false, false, glm::mat4(1.0f) }, { 0, false, false, glm::mat4(1.0f) } };
static int temporalSet = 0;
bool taaHistoryHold = false;   // comparing TAA itself: the half without it leaves the history alone

void useTemporalHistory(int set) {
    if (set == temporalSet) return;
    temporalStates[temporalSet] = { taaCurrent, taaHistoryValid, previousValid, previousViewProj };
    temporalSet = set;
    const TemporalState& t = temporalStates[set];
    taaCurrent = t.current;
    taaHistoryValid = t.historyValid;
    previousValid = t.previousValid;
    previousViewProj = t.previousViewProj;
    taaFBO = taaFBOs + set * 2;
    taaTexture = taaTextures + set * 2;
}
static int jitterIndex = 0;
static GLuint sceneColorTexture = 0;   // what the tone mapping shows: the resolved scene, after TAA and blur

// the finish of the picture: a color grade from a 3D lookup table (32 x 32 x 32, made here from a few
// formulas), a vignette, chromatic aberration at the edges, and dirt on the lens lit up by the bloom
int colorGrade = GRADE_FILM;
bool vignetteEnabled = true, chromaticAberrationEnabled = true, lensDirtEnabled = true;
const char* COLOR_GRADE_NAMES[COLOR_GRADES] = { "None", "Film", "Cold", "Faded" };
static GLuint gradeLuts[COLOR_GRADES] = { 0 };
static GLuint lensDirtTexture = 0;
const int LUT_SIZE = 32;

static glm::vec3 gradeColor(int grade, glm::vec3 c) {
    float lum = glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    switch (grade) {
    case GRADE_FILM: {   // a soft S-curve, teal shadows and warm highlights, a little more color
        c = glm::mix(glm::vec3(lum), c, 1.12f);
        glm::vec3 s = c * c * (3.0f - 2.0f * c);
        c = glm::mix(c, s, 0.35f);
        c += (1.0f - lum) * glm::vec3(-0.015f, 0.005f, 0.025f) + lum * glm::vec3(0.025f, 0.008f, -0.02f);
        break;
    }
    case GRADE_COLD: {   // a grey winter morning: blue, less color, darker reds
        c = glm::mix(glm::vec3(lum), c, 0.75f);
        c *= glm::vec3(0.93f, 0.98f, 1.06f);
        c = glm::mix(c, c * c * (3.0f - 2.0f * c), 0.2f);
        break;
    }
    case GRADE_FADED: {   // old film: the blacks lifted, the whites lowered, the colors washed out
        c = glm::mix(glm::vec3(lum), c, 0.7f);
        c = glm::mix(glm::vec3(0.06f, 0.055f, 0.07f), glm::vec3(0.93f, 0.91f, 0.86f), c);
        break;
    }
    default: break;
    }
    return glm::clamp(c, 0.0f, 1.0f);
}

static void createGradeLuts() {
    std::vector<unsigned char> data(LUT_SIZE * LUT_SIZE * LUT_SIZE * 3);
    for (int g = 0; g < COLOR_GRADES; g++) {
        for (int b = 0; b < LUT_SIZE; b++) for (int gg = 0; gg < LUT_SIZE; gg++) for (int r = 0; r < LUT_SIZE; r++) {
            glm::vec3 c = gradeColor(g, glm::vec3(r, gg, b) / (float)(LUT_SIZE - 1));
            size_t i = ((size_t)(b * LUT_SIZE + gg) * LUT_SIZE + r) * 3;
            data[i] = (unsigned char)(c.r * 255.0f + 0.5f);
            data[i + 1] = (unsigned char)(c.g * 255.0f + 0.5f);
            data[i + 2] = (unsigned char)(c.b * 255.0f + 0.5f);
        }
        glGenTextures(1, &gradeLuts[g]);
        glBindTexture(GL_TEXTURE_3D, gradeLuts[g]);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGB8, LUT_SIZE, LUT_SIZE, LUT_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, data.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum wrap : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R }) glTexParameteri(GL_TEXTURE_3D, wrap, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_3D, 0);
}

// dirt on the lens: soft round specks of different sizes and a few smears, drawn once into a texture
static void createLensDirt() {
    const int W = 512, H = 288;
    std::vector<float> dirt(W * H, 0.0f);
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int k = 0; k < 140; k++) {
        float cx = u(rng) * W, cy = u(rng) * H, radius = 3.0f + 22.0f * u(rng) * u(rng), strength = 0.15f + 0.6f * u(rng);
        float stretch = k < 12 ? 3.0f + 4.0f * u(rng) : 1.0f;   // the first few are smears
        float angle = u(rng) * 3.14159f, ca = cos(angle), sa = sin(angle);
        int r = (int)(radius * stretch) + 2;
        for (int y = glm::max((int)cy - r, 0); y < glm::min((int)cy + r, H); y++) {
            for (int x = glm::max((int)cx - r, 0); x < glm::min((int)cx + r, W); x++) {
                float dx = x - cx, dy = y - cy;
                float along = (dx * ca + dy * sa) / stretch, across = -dx * sa + dy * ca;
                float d = sqrt(along * along + across * across) / radius;
                if (d < 1.0f) dirt[y * W + x] += strength * (1.0f - d * d) * (0.7f + 0.3f * (d > 0.8f ? 1.0f : 0.0f));
            }
        }
    }
    std::vector<unsigned char> pixels(W * H);
    for (int i = 0; i < W * H; i++) pixels[i] = (unsigned char)(glm::clamp(dirt[i], 0.0f, 1.0f) * 255.0f);
    glGenTextures(1, &lensDirtTexture);
    glBindTexture(GL_TEXTURE_2D, lensDirtTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, W, H, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void initPostProcess() {
    createGradeLuts();
    createLensDirt();
    bloomShader.loadShader("shaders/screen.vert", "shaders/bloom.frag");
    godRaysShader.loadShader("shaders/screen.vert", "shaders/godrays.frag");
    ssaoShader.loadShader("shaders/screen.vert", "shaders/ssao.frag");
    ssgiShader.loadShader("shaders/screen.vert", "shaders/ssgi.frag");
    volumetricShader.loadShader("shaders/screen.vert", "shaders/volumetric.frag");
    exposureShader.loadShader("shaders/screen.vert", "shaders/exposure.frag");

    for (int i = 0; i < 2; i++) createTarget(adaptedFBO[i], adaptedTexture[i], 1, 1, GL_R32F, GL_NEAREST);

    std::mt19937 rng(1);
    std::uniform_real_distribution<float> random01(0.0f, 1.0f);
    for (int i = 0; i < SSAO_SAMPLES; i++) {
        glm::vec3 s(random01(rng) * 2.0f - 1.0f, random01(rng) * 2.0f - 1.0f, random01(rng));
        s = glm::normalize(s) * random01(rng);
        float scale = (float)i / SSAO_SAMPLES;
        s *= glm::mix(0.1f, 1.0f, scale * scale);
        ssaoKernel.push_back(s);
    }
    ssaoShader.useShaderProgram();
    ssaoShader.setVec3s("kernel", SSAO_SAMPLES, &ssaoKernel[0]);
    taaShader.loadShader("shaders/screen.vert", "shaders/taa.frag");
    motionBlurShader.loadShader("shaders/screen.vert", "shaders/motionblur.frag");
}

static void createFinishBuffers(int width, int height);

// the half-resolution targets of the effects (made again when the window changes size)
void createPostProcessBuffers(int width, int height) {
    int w = glm::max(width / 2, 1), h = glm::max(height / 2, 1);
    for (int i = 0; i < 2; i++) {
        createTarget(bloomFBO[i], bloomTexture[i], w, h, GL_RGBA16F);
        createTarget(ssaoFBO[i], ssaoTexture[i], w, h, GL_R8);
        createTarget(ssgiFBO[i], ssgiTexture[i], w, h, GL_RGBA16F);
    }
    createTarget(godRaysFBO, godRaysTexture, w, h, GL_RGBA16F);
    for (int i = 0; i < 2; i++) createTarget(volumetricFBO[i], volumetricTexture[i], w, h, GL_RGBA16F);
    for (int i = 0; i < 4; i++) createTarget(taaFBOs[i], taaTextures[i], width, height, GL_RGBA16F);
    for (TemporalState& t : temporalStates) t.historyValid = false;
    createTarget(blurFBO, blurTexture, width, height, GL_RGBA16F);
    taaHistoryValid = false;
    createFinishBuffers(width, height);
    createTarget(luminanceFBO, luminanceTexture, w, h, GL_R16F);
    glBindTexture(GL_TEXTURE_2D, luminanceTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// the final picture before the antialiasing and sharpening passes (colors for the screen, 8 bits sRGB)
static GLuint ldrFBO = 0, ldrTexture = 0, aaFBO = 0, aaTexture = 0;
static gps::Shader fxaaShader, sharpenShader;
const char* DEBUG_VIEW_NAMES[DEBUG_VIEWS] = { "Off", "Depth", "Ambient occlusion", "Bloom", "God rays / light beams",
                                             "Normals", "Shadow cascades", "Albedo (textures)", "Lighting only" };
bool fxaaEnabled = false;
bool sharpenEnabled = true;
float sharpness = 0.4f;
bool lensFlareEnabled = true;
bool depthOfFieldEnabled = false;
float aperture = 1.0f;
int debugView = 0;

static void createFinishBuffers(int width, int height) {
    createTarget(ldrFBO, ldrTexture, width, height, GL_SRGB8_ALPHA8);
    createTarget(aaFBO, aaTexture, width, height, GL_SRGB8_ALPHA8);
    if (!fxaaShader.shaderProgram) {
        fxaaShader.loadShader("shaders/screen.vert", "shaders/fxaa.frag");
        sharpenShader.loadShader("shaders/screen.vert", "shaders/sharpen.frag");
    }
}

void deletePostProcessBuffers() {
    deleteTarget(ldrFBO, ldrTexture);
    deleteTarget(aaFBO, aaTexture);
    for (int i = 0; i < 2; i++) {
        deleteTarget(bloomFBO[i], bloomTexture[i]);
        deleteTarget(ssaoFBO[i], ssaoTexture[i]);
        deleteTarget(ssgiFBO[i], ssgiTexture[i]);
    }
    deleteTarget(godRaysFBO, godRaysTexture);
    for (int i = 0; i < 2; i++) deleteTarget(volumetricFBO[i], volumetricTexture[i]);
    for (int i = 0; i < 4; i++) deleteTarget(taaFBOs[i], taaTextures[i]);
    deleteTarget(blurFBO, blurTexture);
    deleteTarget(luminanceFBO, luminanceTexture);
}

void drawFullscreen() {
    glBindVertexArray(screenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void bindTexture(int unit, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

// SSAO (screen-space ambient occlusion)
void renderSSAO() {
    ssaoShader.useShaderProgram();
    ssaoShader.setInt("depthTexture", 0);
    ssaoShader.setInt("image", 1);
    ssaoShader.setMat4("projection", projection);
    ssaoShader.setMat4("invProjection", glm::inverse(projection));
    ssaoShader.setFloat("radius", SSAO_RADIUS);
    ssaoShader.setInt("gtao", gtaoEnabled);
    ssaoShader.setVec2("texelSize", glm::vec2(1.0f / glm::max(sceneWidth / 2, 1), 1.0f / glm::max(sceneHeight / 2, 1)));
    bindTexture(0, resolveDepthTexture);

    ssaoShader.setInt("mode", 0);
    glBindFramebuffer(GL_FRAMEBUFFER, ssaoFBO[0]);
    drawFullscreen();
    ssaoShader.setInt("mode", 1);
    bindTexture(1, ssaoTexture[0]);
    glBindFramebuffer(GL_FRAMEBUFFER, ssaoFBO[1]);
    drawFullscreen();
}

// SSGI: one bounce of the light on the screen (ssgi.frag), half resolution, then blurred
void renderSSGI() {
    ssgiShader.useShaderProgram();
    ssgiShader.setInt("depthTexture", 0);
    ssgiShader.setInt("colorTexture", 1);
    ssgiShader.setInt("image", 2);
    ssgiShader.setMat4("projection", projection);
    ssgiShader.setMat4("invProjection", glm::inverse(projection));
    ssgiShader.setFloat("radius", SSGI_RADIUS);
    ssgiShader.setVec2("texelSize", glm::vec2(1.0f / glm::max(sceneWidth / 2, 1), 1.0f / glm::max(sceneHeight / 2, 1)));
    bindTexture(0, resolveDepthTexture);
    bindTexture(1, resolveTexture);
    ssgiShader.setInt("mode", 0);
    glBindFramebuffer(GL_FRAMEBUFFER, ssgiFBO[0]);
    drawFullscreen();
    ssgiShader.setInt("mode", 1);
    bindTexture(2, ssgiTexture[0]);
    glBindFramebuffer(GL_FRAMEBUFFER, ssgiFBO[1]);
    drawFullscreen();
}

// where the sun is on the screen (0..1) and how strong its rays are (0 = not visible)
float sunOnScreen(glm::vec2& screenPos) {
    glm::vec3 sun = sunDirection(timeOfDay);
    glm::vec4 clip = projection * glm::mat4(glm::mat3(view)) * glm::vec4(sun, 0.0f);   // the sun as a point at infinity
    if (clip.w <= 0.0f) return 0.0f;
    glm::vec2 ndc = glm::vec2(clip) / clip.w;
    screenPos = ndc * 0.5f + 0.5f;
    float offScreen = glm::max(fabs(ndc.x), fabs(ndc.y));
    return glm::smoothstep(-0.02f, 0.05f, sun.y) * (1.0f - glm::smoothstep(1.0f, 1.8f, offScreen));
}

// god rays
void renderGodRays(float intensity, const glm::vec2& sunPos) {
    godRaysShader.useShaderProgram();
    godRaysShader.setInt("sceneTexture", 0);
    godRaysShader.setInt("depthTexture", 1);
    godRaysShader.setVec2("sunPosition", sunPos);
    godRaysShader.setFloat("intensity", intensity);
    godRaysShader.setFloat("aspect", (float)sceneWidth / (float)glm::max(sceneHeight, 1));
    godRaysShader.setInt("samples", GOD_RAY_SAMPLES);
    bindTexture(0, resolveTexture);
    bindTexture(1, resolveDepthTexture);
    glBindFramebuffer(GL_FRAMEBUFFER, godRaysFBO);
    drawFullscreen();
}

// bloom
void renderBloom() {
    bloomShader.useShaderProgram();
    bloomShader.setInt("image", 0);
    bloomShader.setFloat("threshold", BLOOM_THRESHOLD);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[0]);
    bloomShader.setInt("mode", 0);
    bindTexture(0, resolveTexture);
    drawFullscreen();

    bloomShader.setInt("mode", 1);
    glm::vec2 texel(1.0f / glm::max(sceneWidth / 2, 1), 1.0f / glm::max(sceneHeight / 2, 1));
    // separable Gaussian blur: horizontal, then vertical (ping-pong)
    for (int i = 0; i < BLOOM_BLUR_PASSES; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[1]);
        bloomShader.setVec2("direction", glm::vec2(texel.x, 0.0f));
        bindTexture(0, bloomTexture[0]);
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[0]);
        bloomShader.setVec2("direction", glm::vec2(0.0f, texel.y));
        bindTexture(0, bloomTexture[1]);
        drawFullscreen();
    }
}

// light beams
void renderLightBeams() {
    volumetricShader.useShaderProgram();
    volumetricShader.setInt("depthTexture", 0);
    volumetricShader.setInt("spotShadowMaps", 1);
    volumetricShader.setMat4("invProjection", glm::inverse(projection));
    volumetricShader.setMat4("invView", glm::inverse(view));
    float density = 0.007f + (fogEnabled ? fogDensity * 8.0f : 0.0f) + 0.015f * precipitation + 0.02f * groundFogAmount();
    volumetricShader.setFloat("density", density);
    volumetricShader.setFloat("maxDistance", LIGHT_BEAM_DISTANCE);
    volumetricShader.setInt("steps", LIGHT_BEAM_STEPS);

    std::vector<glm::vec3> spotPositions, spotDirections;
    for (const SpotLight& spot : SPOT_LIGHTS) {
        spotPositions.push_back(spot.position);
        spotDirections.push_back(glm::normalize(spot.target - spot.position));
    }
    int spots = floodlightsOn ? (int)glm::min(SPOT_LIGHTS.size(), (size_t)4) : 0;
    volumetricShader.setInt("numSpotLights", spots);
    volumetricShader.setVec3s("spotLightPos", (int)spotPositions.size(), &spotPositions[0]);
    volumetricShader.setVec3s("spotLightDir", (int)spotDirections.size(), &spotDirections[0]);
    volumetricShader.setVec3("spotLightColor", SPOT_COLOR);
    volumetricShader.setFloat("spotCutOff", cos(glm::radians(SPOT_INNER_ANGLE)));
    volumetricShader.setFloat("spotOuterCutOff", cos(glm::radians(SPOT_OUTER_ANGLE)));
    volumetricShader.setMat4s("spotLightSpace", 4, &spotLightSpaceMatrices[0]);
    volumetricShader.setVec2("spotShadowNearFar", glm::vec2(SPOT_SHADOW_NEAR, SPOT_SHADOW_FAR));
    // the cones of the nearest lamps and headlights: faint in clear air, thick in fog, rain and mist
    glm::vec3 lamps[16];
    float levels[16];
    int lampCount = nightMode && clusteredLightsEnabled ? nearestLamps(cameraPosition(), 16, lamps) : 0;
    for (int i = 0; i < lampCount; i++) levels[i] = lampLevel(lamps[i]);
    volumetricShader.setInt("numLampCones", lampCount);
    if (lampCount > 0) {
        volumetricShader.setVec3s("lampConePos", lampCount, lamps);
        glUniform1fv(glGetUniformLocation(volumetricShader.shaderProgram, "lampConeLevel"), lampCount, levels);
    }
    volumetricShader.setVec3("lampConeColor", LAMP_COLOR);
    int heads = nightMode ? (int)glm::min(carHeadPositions.size(), (size_t)12) : 0;
    volumetricShader.setInt("numHeadlights", heads);
    if (heads > 0) {
        volumetricShader.setVec3s("headlightPos", heads, &carHeadPositions[0]);
        volumetricShader.setVec3s("headlightDir", heads, &carHeadDirections[0]);
    }
    volumetricShader.setVec3("headlightColor", glm::vec3(2.4f, 2.2f, 1.8f));
    float coneDensity = 0.0006f + (fogEnabled ? fogDensity * 3.0f : 0.0f) + 0.0035f * precipitation + 0.01f * groundFogAmount();
    volumetricShader.setFloat("coneDensity", lightConesEnabled ? coneDensity : 0.0f);
    bindTexture(0, resolveDepthTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowTexture);
    glBindFramebuffer(GL_FRAMEBUFFER, volumetricFBO[0]);
    drawFullscreen();
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    bloomShader.useShaderProgram();
    bloomShader.setInt("image", 0);
    bloomShader.setInt("mode", 1);
    glm::vec2 texel(1.0f / glm::max(sceneWidth / 2, 1), 1.0f / glm::max(sceneHeight / 2, 1));
    glBindFramebuffer(GL_FRAMEBUFFER, volumetricFBO[1]);
    bloomShader.setVec2("direction", glm::vec2(texel.x, 0.0f));
    bindTexture(0, volumetricTexture[0]);
    drawFullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, volumetricFBO[0]);
    bloomShader.setVec2("direction", glm::vec2(0.0f, texel.y));
    bindTexture(0, volumetricTexture[1]);
    drawFullscreen();
}

// auto exposure
void renderExposure() {
    exposureShader.useShaderProgram();
    exposureShader.setInt("image", 0);
    exposureShader.setInt("previous", 1);
    exposureShader.setInt("mode", 0);
    bindTexture(0, resolveTexture);
    glBindFramebuffer(GL_FRAMEBUFFER, luminanceFBO);
    drawFullscreen();
    glBindTexture(GL_TEXTURE_2D, luminanceTexture);
    glGenerateMipmap(GL_TEXTURE_2D);

    int w = glm::max(sceneWidth / 2, 1), h = glm::max(sceneHeight / 2, 1);
    float lowestMip = floor(log2((float)glm::max(w, h)));
    int previous = adaptedCurrent;
    adaptedCurrent = 1 - adaptedCurrent;
    exposureShader.setInt("mode", 1);
    exposureShader.setFloat("lowestMip", lowestMip);
    exposureShader.setFloat("deltaTime", deltaTime);
    exposureShader.setInt("snap", exposureSnap);
    bindTexture(1, adaptedTexture[previous]);
    glBindFramebuffer(GL_FRAMEBUFFER, adaptedFBO[adaptedCurrent]);
    glViewport(0, 0, 1, 1);
    drawFullscreen();
    glViewport(0, 0, w, h);
    exposureSnap = false;
}

float godRaysIntensity = 0.0f;

static float halton(int index, int base) {
    float f = 1.0f, r = 0.0f;
    for (int i = index; i > 0; i /= base) {
        f /= base;
        r += f * (i % base);
    }
    return r;
}

bool postProcessActive();

bool taaActive() {
    return taaEnabled && postProcessActive() && debugView == 0;
}

// this frame's offset of the projection, in pixels (-0.5..0.5): 8 points of the Halton (2, 3) sequence
glm::vec2 taaJitter() {
    if (!taaActive()) return glm::vec2(0.0f);
    jitterIndex = (jitterIndex + 1) % 8;
    return glm::vec2(halton(jitterIndex + 1, 2) - 0.5f, halton(jitterIndex + 1, 3) - 0.5f);
}

// TAA, then the motion blur, each from one full-size HDR picture into the next
static void renderTemporal(bool active) {
    sceneColorTexture = resolveTexture;
    glm::mat4 viewProj = projection * view;   // without the jitter: renderFrame took it off after the scene
    glm::mat4 invViewProj = glm::inverse(viewProj);
    if (!previousValid) previousViewProj = viewProj;
    glViewport(0, 0, sceneWidth, sceneHeight);
    glm::vec2 texel(1.0f / sceneWidth, 1.0f / sceneHeight);
    if (active && taaActive()) {
        gpuMark(PASS_TAA);
        int next = 1 - taaCurrent;
        taaShader.useShaderProgram();
        taaShader.setInt("currentTexture", 0);
        taaShader.setInt("historyTexture", 1);
        taaShader.setInt("depthTexture", 2);
        taaShader.setMat4("invViewProj", invViewProj);
        taaShader.setMat4("prevViewProj", previousViewProj);
        taaShader.setVec2("texelSize", texel);
        taaShader.setInt("historyValid", taaHistoryValid);
        bindTexture(0, resolveTexture);
        bindTexture(1, taaTexture[taaCurrent]);
        bindTexture(2, resolveDepthTexture);
        glBindFramebuffer(GL_FRAMEBUFFER, taaFBO[next]);
        drawFullscreen();
        taaCurrent = next;
        taaHistoryValid = true;
        sceneColorTexture = taaTexture[next];
    } else if (!taaHistoryHold) {
        taaHistoryValid = false;
    }
    if (active && motionBlurEnabled && debugView == 0 && previousValid) {
        gpuMark(PASS_MOTION_BLUR);
        motionBlurShader.useShaderProgram();
        motionBlurShader.setInt("image", 0);
        motionBlurShader.setInt("depthTexture", 1);
        motionBlurShader.setMat4("invViewProj", invViewProj);
        motionBlurShader.setMat4("prevViewProj", previousViewProj);
        motionBlurShader.setFloat("shutterScale", MOTION_BLUR_SHUTTER / glm::max(deltaTime, 1e-3f));
        motionBlurShader.setVec2("texelSize", texel);
        bindTexture(0, sceneColorTexture);
        bindTexture(1, resolveDepthTexture);
        glBindFramebuffer(GL_FRAMEBUFFER, blurFBO);
        drawFullscreen();
        sceneColorTexture = blurTexture;
    }
    previousViewProj = viewProj;
    previousValid = true;
}

bool postProcessActive() {
    return viewMode == VIEW_SOLID;
}

void renderPostProcess() {
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);   // linear values, not colors for the screen
    glViewport(0, 0, glm::max(sceneWidth / 2, 1), glm::max(sceneHeight / 2, 1));

    bool active = postProcessActive();
    if (active && ssaoEnabled) { gpuMark(PASS_SSAO); renderSSAO(); }
    if (active && ssgiEnabled) { gpuMark(PASS_SSGI); renderSSGI(); }
    glm::vec2 sunPos(0.5f);
    godRaysIntensity = (active && godRaysEnabled) ? sunOnScreen(sunPos) : 0.0f;
    if (godRaysIntensity > 0.0f) { gpuMark(PASS_GOD_RAYS); renderGodRays(godRaysIntensity, sunPos); }
    lightBeamsDrawn = active && lightBeamsEnabled && (floodlightsOn || nightMode);
    if (lightBeamsDrawn) { gpuMark(PASS_LIGHT_BEAMS); renderLightBeams(); }
    if (active && bloomEnabled) { gpuMark(PASS_BLOOM); renderBloom(); }
    if (active && autoExposureEnabled) { gpuMark(PASS_EXPOSURE); renderExposure(); }
    renderTemporal(active);

    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}

// draws the resolved scene over the whole window
// the lights that can flare: the sun by day, the floodlights that face the camera, the nearest headlights
static void setLensFlares(gps::Shader& shader) {
    std::vector<glm::vec3> sources, colors;
    glm::vec3 camera = cameraPosition();
    auto onScreen = [&](const glm::vec3& p, glm::vec2& uv) {
        glm::vec4 clip = projection * view * glm::vec4(p, 1.0f);
        if (clip.w <= 0.0f) return false;
        uv = glm::vec2(clip) / clip.w * 0.5f + 0.5f;
        return uv.x > -0.1f && uv.x < 1.1f && uv.y > -0.1f && uv.y < 1.1f;
    };
    glm::vec2 sunUv;
    float sun = sunOnScreen(sunUv) * (1.0f - overcast);
    if (sun > 0.0f) {
        sources.push_back(glm::vec3(sunUv, 0.0f));
        colors.push_back(lightColor * sun * 0.6f);
    }
    if (floodlightsOn) {
        for (const SpotLight& spot : SPOT_LIGHTS) {
            glm::vec2 uv;
            if (sources.size() >= 6 || !onScreen(spot.position, uv)) continue;
            float facing = glm::dot(glm::normalize(spot.target - spot.position), glm::normalize(camera - spot.position));
            if (facing < 0.5f) continue;
            sources.push_back(glm::vec3(uv, glm::distance(camera, spot.position)));
            colors.push_back(glm::vec3(1.0f, 0.97f, 0.92f) * glm::smoothstep(0.5f, 0.95f, facing) * 1.5f);
        }
    }
    shader.setInt("flareCount", lensFlareEnabled ? (int)sources.size() : 0);
    if (lensFlareEnabled && !sources.empty()) {
        shader.setVec3s("flareSource", (int)sources.size(), &sources[0]);
        shader.setVec3s("flareColor", (int)colors.size(), &colors[0]);
    }
}

// a full-screen pass of a finishing shader from one picture into the next
static void finishPass(gps::Shader& shader, GLuint source, GLuint target) {
    shader.useShaderProgram();
    shader.setInt("image", 0);
    shader.setVec2("texelSize", glm::vec2(1.0f / sceneWidth, 1.0f / sceneHeight));
    shader.setFloat("sharpness", sharpness);
    bindTexture(0, source);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    drawFullscreen();
}

// the chimneys of the power plant, on the screen, and how hot the day is (clear, the sun high, dry)
bool heatHazeEnabled = true;
bool lensRainEnabled = true;
static void setHeatHaze(gps::Shader& shader, bool on) {
    glm::vec4 sources[4];
    int n = 0;
    glm::mat4 viewProj = projection * view;
    if (on && heatHazeEnabled && smokeEnabled) {
        for (const SmokeEmitter& e : SMOKE_EMITTERS) {
            if (n == 4) break;
            glm::vec3 world = glm::vec3(placed(powerPlantPlace) * glm::vec4(e.position, 1.0f));
            glm::vec4 clip = viewProj * glm::vec4(world, 1.0f);
            if (clip.w <= 1.0f) continue;
            glm::vec2 uv = glm::vec2(clip) / clip.w * 0.5f + 0.5f;
            float height = HEAT_PLUME_HEIGHT * projection[1][1] * 0.5f / clip.w;   // of the screen
            if (uv.x < -0.5f || uv.x > 1.5f || uv.y > 1.2f || height < 0.003f) continue;
            sources[n++] = glm::vec4(uv, height, clip.w);
        }
    }
    shader.setInt("heatSources", n);
    for (int i = 0; i < n; i++) shader.setVec4("heatSource[" + std::to_string(i) + "]", sources[i]);
    glm::vec3 sun = sunDirection(timeOfDay);
    float hot = glm::smoothstep(0.35f, 0.7f, sun.y) * (1.0f - overcast) * (1.0f - snowCover) * (1.0f - wetness);
    shader.setFloat("heatShimmer", on && heatHazeEnabled ? hot : 0.0f);
    shader.setFloat("hazeTime", (float)fmod(glfwGetTime(), 1000.0));
    shader.setFloat("lensRain", on && lensRainEnabled && rainEnabled && !photoMode ? precipitation : 0.0f);
}

void renderScreenQuad() {
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_DEPTH_TEST);
    bool fxaa = fxaaEnabled && debugView == 0, sharpen = sharpenEnabled && debugView == 0;
    if (fxaa || sharpen) glBindFramebuffer(GL_FRAMEBUFFER, ldrFBO);
    screenShader.useShaderProgram();
    bool active = postProcessActive();
    screenShader.setInt("screenTexture", 0);
    screenShader.setInt("bloomTexture", 1);
    screenShader.setInt("godRaysTexture", 2);
    screenShader.setInt("ssaoTexture", 3);
    bindTexture(0, sceneColorTexture ? sceneColorTexture : resolveTexture);
    bindTexture(1, bloomTexture[0]);
    bindTexture(2, godRaysTexture);
    bindTexture(3, ssaoTexture[1]);
    bindTexture(4, adaptedTexture[adaptedCurrent]);
    bindTexture(5, volumetricTexture[0]);
    glActiveTexture(GL_TEXTURE0);
    screenShader.setInt("adaptedTexture", 4);
    screenShader.setInt("lightBeamsTexture", 5);
    screenShader.setFloat("lightBeamsStrength", lightBeamsDrawn ? 1.0f : 0.0f);
    screenShader.setInt("autoExposure", active && autoExposureEnabled);
    screenShader.setFloat("exposureKey", EXPOSURE_KEY);
    screenShader.setVec2("exposureLimits", glm::vec2(MIN_EXPOSURE, MAX_EXPOSURE));
    screenShader.setFloat("bloomStrength", (active && bloomEnabled) ? BLOOM_STRENGTH : 0.0f);
    screenShader.setFloat("godRaysStrength", godRaysIntensity > 0.0f ? GOD_RAYS_STRENGTH : 0.0f);
    screenShader.setFloat("ssaoStrength", (active && ssaoEnabled) ? SSAO_STRENGTH : 0.0f);
    bindTexture(9, ssgiTexture[1]);
    glActiveTexture(GL_TEXTURE0);
    screenShader.setInt("giTexture", 9);
    screenShader.setFloat("giStrength", (active && ssgiEnabled && debugView == 0) ? SSGI_STRENGTH : 0.0f);
    screenShader.setFloat("exposure", EXPOSURE);
    screenShader.setFloat("fade", screenFade);
    screenShader.setFloat("gloom", gloomFilter);
    screenShader.setFloat("grainSeed", (float)fmod(glfwGetTime() * 7.13, 100.0));
    bindTexture(6, resolveDepthTexture);
    glActiveTexture(GL_TEXTURE0);
    screenShader.setInt("depthTexture", 6);
    screenShader.setVec2("nearFar", glm::vec2(nearPlane, FAR_PLANE));
    screenShader.setFloat("aspect", (float)sceneWidth / (float)glm::max(sceneHeight, 1));
    screenShader.setInt("depthOfField", depthOfFieldEnabled && debugView == 0);
    screenShader.setFloat("aperture", aperture);
    screenShader.setInt("debugView", debugView);
    bool finish = active && debugView == 0;
    glActiveTexture(GL_TEXTURE0 + 7);
    glBindTexture(GL_TEXTURE_2D, lensDirtTexture);
    glActiveTexture(GL_TEXTURE0 + 8);
    glBindTexture(GL_TEXTURE_3D, gradeLuts[glm::clamp(colorGrade, 0, COLOR_GRADES - 1)]);
    glActiveTexture(GL_TEXTURE0);
    screenShader.setInt("lensDirt", 7);
    screenShader.setInt("gradeLut", 8);
    screenShader.setInt("colorGrade", finish ? colorGrade : 0);
    screenShader.setFloat("lensDirtStrength", finish && lensDirtEnabled && bloomEnabled ? LENS_DIRT_STRENGTH : 0.0f);
    screenShader.setFloat("vignette", finish && vignetteEnabled ? VIGNETTE_STRENGTH : 0.0f);
    screenShader.setFloat("chromaticAberration", finish && chromaticAberrationEnabled ? CHROMATIC_ABERRATION : 0.0f);
    setHeatHaze(screenShader, finish);
    setLensFlares(screenShader);
    drawFullscreen();
    // FXAA, then sharpening, each from one picture into the next and the last one into the window
    if (fxaa) finishPass(fxaaShader, ldrTexture, sharpen ? aaFBO : 0);
    if (sharpen) finishPass(sharpenShader, fxaa ? aaTexture : ldrTexture, 0);
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}
