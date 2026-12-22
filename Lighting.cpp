#include "Lighting.hpp"
#include <algorithm>
#include "Atmosphere.hpp"
#include "Scene.hpp"
#include "SnowTracks.hpp"
#include "Renderer.hpp"
#include "Weather.hpp"
#include "stb_image.h"

#include <cfloat>

glm::vec3 lightDir;
glm::vec3 lightColor;

float timeOfDay = DAY_TIME;
bool dayCycleRunning = false;
float dayCycleSpeed = DEFAULT_DAY_CYCLE_SPEED;

float timeLapseFactor() {
    return dayCycleRunning ? glm::clamp(dayCycleSpeed / DEFAULT_DAY_CYCLE_SPEED, 1.0f, 12.0f) : 1.0f;
}
float dayFactor = 1.0f;
float daySkyAngle = 0.0f, nightSkyAngle = 0.0f;
bool windowsLit = false, nightMode = false, floodlightsOn = false;
std::vector<glm::vec3> LAMP_POSITIONS = {
    {-60.0f, 0.0f, 130.0f}, {-20.0f, 0.0f, 130.0f}, {20.0f, 0.0f, 130.0f}, {60.0f, 0.0f, 130.0f},
    {-60.0f, 0.0f, 170.0f}, {-20.0f, 0.0f, 170.0f}, {20.0f, 0.0f, 170.0f}, {60.0f, 0.0f, 170.0f},
    {-195.0f, 0.0f, 175.0f}, {-145.0f, 0.0f, 175.0f},
    {-455.0f, 0.0f, 186.0f}, {-385.0f, 0.0f, 186.0f},
    {89.1f, 0.4f, 186.0f}, {110.9f, 0.4f, 206.0f}, {84.0f, 0.3f, 35.06f}, {116.0f, 0.3f, 39.08f},
};
std::vector<SpotLight> SPOT_LIGHTS = {
    {{-5.0f, 15.3f, 86.0f}, {0.0f, 60.0f, 70.0f}},
    {{5.0f, 15.3f, 86.0f},  {0.0f, 60.0f, 70.0f}},
    {{25.0f, 15.3f, 86.0f}, {13.0f, 40.0f, 68.0f}},
};

bool fogEnabled = true;
int fogMode = FOG_EXP2;
float fogDensity = 0.0012f;

void initUniforms() {
    myBasicShader.useShaderProgram();
    myBasicShader.setFloat("ditherKeep", 1.0f);

    view = myCamera.getViewMatrix();
    myBasicShader.setMat4("view", view);

    uploadProjection(myWindow.getWindowDimensions().width, myWindow.getWindowDimensions().height);

    std::vector<glm::vec3> lightPositions;
    for (const glm::vec3& base : LAMP_POSITIONS) {
        lightPositions.push_back(base + glm::vec3(0.0f, LAMP_LIGHT_HEIGHT, 0.0f));
    }
    myBasicShader.setVec3s("pointLightPos", (int)lightPositions.size(), &lightPositions[0]);
    myBasicShader.setVec3("pointLightColor", LAMP_COLOR);

    std::vector<glm::vec3> spotPositions, spotDirections;
    for (const SpotLight& spot : SPOT_LIGHTS) {
        spotPositions.push_back(spot.position);
        spotDirections.push_back(glm::normalize(spot.target - spot.position));
    }
    myBasicShader.setVec3s("spotLightPos", (int)spotPositions.size(), &spotPositions[0]);
    myBasicShader.setVec3s("spotLightDir", (int)spotDirections.size(), &spotDirections[0]);
    myBasicShader.setVec3("spotLightColor", SPOT_COLOR);
    myBasicShader.setFloat("spotCutOff", cos(glm::radians(SPOT_INNER_ANGLE)));   // the shader compares cosines
    myBasicShader.setFloat("spotOuterCutOff", cos(glm::radians(SPOT_OUTER_ANGLE)));

    myBasicShader.setInt("flatShading", flatShading);

    applyFog();

    updateDayCycle();
    applyLighting();
}

glm::vec3 sunDirection(float hours) {
    float hourAngle = glm::radians((hours - 12.0f) * 15.0f);   // the sky turns 15 degrees per hour
    float latitude = glm::radians(LATITUDE);
    return glm::vec3(sin(latitude) * cos(hourAngle), cos(latitude) * cos(hourAngle), sin(hourAngle));
}

// the moon: the sun's path, behind it by the phase (new moon: with the sun; full: opposite, up all night).
// It lights the night as much as it is lit, and only while it is above the horizon
int season = SEASON_SUMMER;
static int seasonShadows = SEASON_SUMMER;

// the season for the shaders that draw green things and leaves (and their shadows: the cache is redrawn)
void applySeason() {
    season = glm::clamp(season, 0, SEASONS - 1);
    for (gps::Shader* shader : { &myBasicShader, &depthMapShader }) {
        shader->useShaderProgram();
        shader->setInt("season", season);
    }
    if (season != seasonShadows) {
        seasonShadows = season;
        invalidateShadowCache();
    }
}

float moonPhase = 0.5f;
bool moonPhaseAuto = true;

glm::vec3 moonDirection() {
    return sunDirection(timeOfDay - moonPhase * 24.0f);
}

float moonIllumination() {
    return 0.5f * (1.0f - cos(glm::two_pi<float>() * moonPhase));
}

void updateDayCycle() {
    if (dayCycleRunning) {
        float before = timeOfDay;
        timeOfDay = fmod(timeOfDay + dayCycleSpeed * deltaTime, 24.0f);
        if (moonPhaseAuto && timeOfDay < before) moonPhase = fmod(moonPhase + 1.0f / LUNAR_MONTH_DAYS, 1.0f);   // a new day
    }
    moonPhase -= floor(moonPhase);   // also one read from settings.ini
    glm::vec3 sun = sunDirection(timeOfDay);
    glm::vec3 moon = moonDirection();

    dayFactor = glm::smoothstep(-0.15f, 0.05f, sun.y);

    // at night the moon, as lit as its phase and dimming as it sets; a little starlight stays
    float moonUp = glm::smoothstep(-0.03f, 0.12f, moon.y);
    glm::vec3 moonLight = MOON_COLOR * (0.12f + 0.88f * moonIllumination() * moonUp);
    lightDir = sun.y > 0.0f ? sun : glm::normalize(glm::vec3(moon.x, glm::max(moon.y, 0.25f), moon.z));
    float sunStrength = glm::smoothstep(-0.05f, 0.25f, sun.y);
    glm::vec3 sunColor = glm::mix(SUNSET_COLOR, SUN_COLOR, glm::smoothstep(0.0f, 0.45f, sun.y));
    lightColor = glm::mix(moonLight, sunColor, sunStrength);

    daySkyAngle = atan2(sun.x, sun.z);   // the glow in the sky photos follows the real sun / moon
    nightSkyAngle = atan2(-sun.x, -sun.z);   // the stars turn with the hour

    myBasicShader.useShaderProgram();
    myBasicShader.setVec3("lightDir", lightDir);
    myBasicShader.setVec3("lightColor", lightColor);

    bool windows = dayFactor < 0.85f, lamps = dayFactor < 0.6f, floodlights = dayFactor < 0.4f;
    if (windows != windowsLit || lamps != nightMode || floodlights != floodlightsOn) {
        windowsLit = windows;
        nightMode = lamps;
        floodlightsOn = floodlights;
        applyLighting();
    }
}

void toggleDayNight() {
    timeOfDay = dayFactor > 0.5f ? NIGHT_TIME : DAY_TIME;
    updateDayCycle();
}

// all the street lamps (the layout's and the town's ~700) in a grid of cells over the map, each cell with the
// list of the lamps that reach it; one buffer texture (lamp_grid.glsl). Built once, the first time it is bound
bool clusteredLightsEnabled = true;
static GLuint lampGridBuffer = 0, lampGridTexture = 0;
static glm::vec2 lampGridOrigin(0.0f);
static glm::ivec2 lampGridSize(0);
static int lampCount = 0;
static std::vector<glm::vec3> allLamps;   // every lamp's light (for the shadows of the nearest)

// one street lamp is broken: it flickers (its light, its bulb, its cone), on a street of the town tour
const glm::vec3 BROKEN_LAMP_NEAR(104.0f, 0.0f, 640.0f);
bool brokenLampEnabled = true;
glm::vec3 brokenLamp(1e9f);   // its light, set with the grid
float brokenLampLevel = 1.0f;

static float flickerHash(float x) {
    return glm::fract(sin(x * 12.9898f) * 43758.5453f);
}

// on for a few seconds, then a burst of stutters, sometimes out for a moment
void updateBrokenLamp() {
    float t = (float)glfwGetTime();
    float period = 7.0f;
    float cycle = floor(t / period);
    float local = t - cycle * period;
    float burst = 1.6f + 2.0f * flickerHash(cycle);
    brokenLampLevel = 1.0f;
    if (local < burst) {
        float slice = floor(t / 0.06f);
        float h = flickerHash(slice + cycle * 17.0f);
        brokenLampLevel = h < 0.45f ? 0.04f : h < 0.6f ? 0.45f : 1.0f;
    } else if (flickerHash(cycle + 0.5f) < 0.25f && local > period - 1.2f) {
        brokenLampLevel = 0.04f;   // out, then it catches again
    }
    if (!brokenLampEnabled) brokenLampLevel = 1.0f;
}

float lampLevel(const glm::vec3& light) {
    return glm::distance(light, brokenLamp) < 0.05f ? brokenLampLevel : 1.0f;
}

int nearestLamps(const glm::vec3& from, int n, glm::vec3* out) {
    std::vector<std::pair<float, int>> byDistance;
    for (int i = 0; i < (int)allLamps.size(); i++) {
        float d = glm::distance(from, allLamps[i]);
        if (d < 150.0f) byDistance.push_back({ d, i });
    }
    int count = glm::min(n, (int)byDistance.size());
    std::partial_sort(byDistance.begin(), byDistance.begin() + count, byDistance.end());
    for (int i = 0; i < count; i++) out[i] = allLamps[byDistance[i].second];
    return count;
}

static void buildLampGrid() {
    std::vector<glm::vec3> lamps;
    std::vector<float> ranges;
    // the lamps of the squares (the layout's) light the facades around them: they reach farther
    for (const glm::vec3& base : LAMP_POSITIONS) {
        lamps.push_back(base + glm::vec3(0.0f, LAMP_LIGHT_HEIGHT, 0.0f));
        ranges.push_back(SQUARE_LAMP_RANGE);
    }
    for (const CityProp& prop : cityProps_) {
        if (prop.car < 0) {
            lamps.push_back(glm::vec3(prop.model * glm::vec4(0.0f, LAMP_LIGHT_HEIGHT, 0.0f, 1.0f)));
            ranges.push_back(LAMP_RANGE);
        }
    }
    lampCount = (int)lamps.size();
    allLamps = lamps;
    float best = 1e9f;
    for (int i = (int)LAMP_POSITIONS.size(); i < (int)lamps.size(); i++) {   // a street lamp of the town
        float d = glm::distance(glm::vec2(lamps[i].x, lamps[i].z), glm::vec2(BROKEN_LAMP_NEAR.x, BROKEN_LAMP_NEAR.z));
        if (d < best) { best = d; brokenLamp = lamps[i]; }
    }
    glm::vec2 low(1e9f), high(-1e9f);
    for (const glm::vec3& l : lamps) {
        low = glm::min(low, glm::vec2(l.x, l.z) - SQUARE_LAMP_RANGE);
        high = glm::max(high, glm::vec2(l.x, l.z) + SQUARE_LAMP_RANGE);
    }
    if (lamps.empty()) { low = glm::vec2(0.0f); high = glm::vec2(LAMP_GRID_CELL); }
    lampGridOrigin = low;
    lampGridSize = glm::max(glm::ivec2(glm::ceil((high - low) / LAMP_GRID_CELL)), glm::ivec2(1));
    std::vector<std::vector<int>> cells(lampGridSize.x * lampGridSize.y);
    for (int i = 0; i < (int)lamps.size(); i++) {
        glm::vec2 p(lamps[i].x, lamps[i].z);
        float range = ranges[i];
        glm::ivec2 a = glm::ivec2(glm::floor((p - range - lampGridOrigin) / LAMP_GRID_CELL));
        glm::ivec2 b = glm::ivec2(glm::floor((p + range - lampGridOrigin) / LAMP_GRID_CELL));
        for (int y = glm::max(a.y, 0); y <= glm::min(b.y, lampGridSize.y - 1); y++) {
            for (int x = glm::max(a.x, 0); x <= glm::min(b.x, lampGridSize.x - 1); x++) {
                // the nearest point of the cell to the lamp: does the light get there at all?
                glm::vec2 cellLow = lampGridOrigin + glm::vec2(x, y) * LAMP_GRID_CELL;
                glm::vec2 nearest = glm::clamp(p, cellLow, cellLow + LAMP_GRID_CELL);
                if (glm::distance(nearest, p) <= range) cells[y * lampGridSize.x + x].push_back(i);
            }
        }
    }
    std::vector<float> data(cells.size() * 4, 0.0f);
    for (size_t c = 0; c < cells.size(); c++) {
        data[c * 4 + 0] = (float)(data.size() / 4);
        data[c * 4 + 1] = (float)cells[c].size();
        for (int i : cells[c]) data.insert(data.end(), { lamps[i].x, lamps[i].y, lamps[i].z, ranges[i] });
    }
    glGenBuffers(1, &lampGridBuffer);
    glBindBuffer(GL_TEXTURE_BUFFER, lampGridBuffer);
    glBufferData(GL_TEXTURE_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
    glGenTextures(1, &lampGridTexture);
    glBindTexture(GL_TEXTURE_BUFFER, lampGridTexture);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, lampGridBuffer);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
}

void bindLampGrid(gps::Shader& shader) {
    if (lampGridTexture == 0) buildLampGrid();
    glActiveTexture(GL_TEXTURE0 + LAMP_GRID_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_BUFFER, lampGridTexture);
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("clusteredLights", clusteredLightsEnabled);
    shader.setInt("lampGrid", LAMP_GRID_TEXTURE_UNIT);
    shader.setVec2("lampGridOrigin", lampGridOrigin);
    shader.setFloat("lampGridCell", LAMP_GRID_CELL);
    glUniform2i(gps::Shader::location(shader.shaderProgram, "lampGridSize"), lampGridSize.x, lampGridSize.y);
    shader.setVec3("brokenLamp", brokenLamp);
    shader.setFloat("brokenLampLevel", brokenLampLevel);
}

int litLampCount() {
    return clusteredLightsEnabled ? lampCount : (int)glm::min(LAMP_POSITIONS.size(), (size_t)16);
}

void applyLighting() {
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("numPointLights", nightMode ? (GLint)glm::min(LAMP_POSITIONS.size(), (size_t)16) : 0);
    myBasicShader.setInt("numSpotLights", floodlightsOn ? (GLint)SPOT_LIGHTS.size() : 0);
    glm::vec3 sky = nightMode ? NIGHT_SKY : DAY_SKY;
    glClearColor(sky.r, sky.g, sky.b, 1.0f);
}

void applyFog() {
    myBasicShader.useShaderProgram();
    myBasicShader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    myBasicShader.setInt("fogMode", fogMode);
}

gps::Shader skyboxShader;
gps::SkyBox daySky, nightSky;

std::vector<std::string> skyFaces(const std::string& folder) {
    std::vector<std::string> faces;
    for (const char* face : { "right", "left", "top", "bottom", "back", "front" })
        faces.push_back(folder + "/" + face + ".jpg");
    return faces;
}

void initSkybox() {
    skyboxShader.loadShader("shaders/skybox.vert", "shaders/skybox.frag");
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    daySky.Load(skyFaces("models/skybox/day"));
    nightSky.Load(skyFaces("models/skybox/night"));

    for (gps::Shader* shader : { &skyboxShader, &myBasicShader }) {
        shader->useShaderProgram();
        shader->setInt("daySky", DAY_SKY_TEXTURE_UNIT);
        shader->setInt("nightSky", NIGHT_SKY_TEXTURE_UNIT);
        shader->setFloat("nightSkyBrightness", NIGHT_SKY_BRIGHTNESS);
    }
}

// how much of each sky (dayFactor), how they are turned, and their textures
// the morning mist: it settles in the low places (the lake, the valleys) before dawn, thickest around
// sunrise, and lifts (rises and thins) as the sun warms the air; less of it in rain, wind blows it away
bool groundFogEnabled = true;
bool airplanesEnabled = true;

float groundFogAmount() {
    if (!groundFogEnabled) return 0.0f;
    float t = timeOfDay;
    float a = glm::smoothstep(3.5f, 5.5f, t) * (1.0f - glm::smoothstep(7.0f, 9.5f, t));
    return a * (1.0f - 0.6f * precipitation) * (1.0f - glm::smoothstep(4.0f, 10.0f, windSpeed));
}

static void setGroundFog(gps::Shader& shader) {
    float a = groundFogAmount();
    float lift = glm::smoothstep(6.5f, 9.5f, timeOfDay);
    shader.setFloat("groundFogDensity", GROUND_FOG_DENSITY * a * (1.0f - 0.6f * lift));
    shader.setFloat("groundFogBase", WATER_LEVEL + 1.0f + 10.0f * lift);
    shader.setFloat("groundFogHeight", 6.0f + 8.0f * lift);
}

void setSkyUniforms(gps::Shader& shader) {
    setGroundFog(shader);
    shader.setFloat("daylight", dayFactor);
    shader.setInt("proceduralSky", proceduralSkyEnabled);
    shader.setFloat("daySkyAngle", proceduralSkyEnabled ? 0.0f : daySkyAngle);   // the computed sky is already where the sun is
    shader.setFloat("nightSkyAngle", nightSkyAngle);
    shader.setVec3("moonDirection", moonDirection());
    shader.setFloat("moonLit", moonIllumination());
    shader.setFloat("skyTime", fmodf(frameTime, 3600.0f));
    shader.setVec3("sunDirection", sunDirection(timeOfDay));
    shader.setVec3("flashDirection", flashDirection);
    shader.setVec3("flashColor", flashColor);
    glActiveTexture(GL_TEXTURE0 + DAY_SKY_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, proceduralSkyEnabled ? atmosphereCubemap : daySky.GetTextureId());
    glActiveTexture(GL_TEXTURE0 + NIGHT_SKY_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, nightSky.GetTextureId());
    glActiveTexture(GL_TEXTURE0);
}

void bindSkyTexture() {
    myBasicShader.useShaderProgram();
    setSkyUniforms(myBasicShader);
    setSkyLightUniforms(myBasicShader);
    bindLampGrid(myBasicShader);
    bindSnowTracks();
}

void renderSkybox() {
    skyboxShader.useShaderProgram();
    skyboxShader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    setSkyUniforms(skyboxShader);
    skyboxShader.setVec3("cameraPos", cameraPosition());
    skyboxShader.setVec2("cloudOffset", cloudOffset);
    skyboxShader.setFloat("cloudCover", cloudCover());
    skyboxShader.setFloat("cloudOvercast", overcast);
    skyboxShader.setFloat("rainbow", rainbowStrength());
    skyboxShader.setInt("planesEnabled", airplanesEnabled);
    skyboxShader.setInt("volumetricClouds", volumetricCloudsEnabled && !reflectionPass);   // the reflection: flat, cheaper
    daySky.Draw(skyboxShader, view, projection);
    applyViewMode();
}

bool shadowsEnabled = true;
bool showShadowMap = false;
GLuint depthMapFBO = 0, depthMapTexture = 0;
bool softShadowsEnabled = true;
gps::Shader depthMapShader;
glm::mat4 lightSpaceMatrices[SHADOW_CASCADES];
float cascadeTexel[SHADOW_CASCADES];
float cascadeDepthRange[SHADOW_CASCADES];
gps::Shader shadowPreviewShader;
GLuint shadowPreviewFBO[SHADOW_CASCADES] = { 0 }, shadowPreviewTexture[SHADOW_CASCADES] = { 0 };
const int SHADOW_PREVIEW_SIZE = 256;
bool depthPass = false;
glm::mat4 depthPassMatrix;
bool spotShadowPass = false;
GLuint spotShadowFBO = 0, spotShadowTexture = 0;

// the static shadow cache: what does not move (the town, the terrain, the landmarks, the far trees) is drawn into
// a cache once and copied into the shadow map every frame; only what moves (cars, people, flags, the ferris
// wheel, the near trees) is drawn on top of the copy. The floodlights never move: their cache stays valid until
// the settings change. The sun's cascades 1 and 2 use a matrix that follows the camera in coarse steps (an
// eighth of the cascade), so their cache stays valid while the camera moves within a step
static GLuint shadowCacheTexture = 0, spotCacheTexture = 0, shadowCacheFBO = 0;
static glm::mat4 cachedCascade[SHADOW_CASCADES];
static bool cascadeCacheValid[SHADOW_CASCADES] = {};
static bool spotCacheValid = false;
const int FIRST_CACHED_CASCADE = 1;   // the nearest cascade is small and full of moving things: always drawn
const float CACHE_STEP = 0.125f;      // the cached cascades move in steps of this fraction of their radius

void invalidateShadowCache() {
    for (bool& valid : cascadeCacheValid) valid = false;
    spotCacheValid = false;
}

static GLuint depthArray(int size, int layers) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, size, size, layers, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return texture;
}

static void initShadowCache() {
    shadowCacheTexture = depthArray(SHADOW_MAP_SIZE, SHADOW_CASCADES);
    spotCacheTexture = depthArray(SPOT_SHADOW_MAP_SIZE, 4);
    glGenFramebuffers(1, &shadowCacheFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowCacheFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowCacheTexture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// draws what does not move into a layer of the cache
static void renderStaticShadow(GLuint cache, int layer) {
    glBindFramebuffer(GL_FRAMEBUFFER, shadowCacheFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, cache, 0, layer);
    glClear(GL_DEPTH_BUFFER_BIT);
    shadowContent = SHADOW_STATIC;
    renderSceneObjects();
    shadowContent = SHADOW_ALL;
}

// copies a cached layer into the shadow map, then draws what moves on top of it
static void renderCachedShadow(GLuint cache, GLuint target, GLuint targetFBO, int layer, int size) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, shadowCacheFBO);
    glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, cache, 0, layer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, targetFBO);
    glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, target, 0, layer);
    glBlitFramebuffer(0, 0, size, size, 0, 0, size, size, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
    shadowContent = SHADOW_DYNAMIC;
    renderSceneObjects();
    shadowContent = SHADOW_ALL;
}
glm::mat4 spotLightSpaceMatrices[4];

void initShadowMap() {
    glGenTextures(1, &depthMapTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depthMapTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, SHADOW_CASCADES, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    glGenFramebuffers(1, &depthMapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthMapTexture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The shadow map framebuffer is incomplete" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glGenTextures(1, &spotShadowTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowTexture);
    // 4 layers for the floodlights, then the street lamps' cube faces, 4 to a layer (LAMP_SHADOW_LAYERS)
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, SPOT_SHADOW_MAP_SIZE, SPOT_SHADOW_MAP_SIZE,
                 4 + LAMP_SHADOW_LAYERS, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glGenFramebuffers(1, &spotShadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spotShadowTexture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The floodlight shadow framebuffer is incomplete" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    initShadowCache();
    shadowPreviewShader.loadShader("shaders/screen.vert", "shaders/shadow_preview.frag");
    for (int i = 0; i < SHADOW_CASCADES; i++) {
        createTarget(shadowPreviewFBO[i], shadowPreviewTexture[i], SHADOW_PREVIEW_SIZE, SHADOW_PREVIEW_SIZE, GL_RGBA8);
    }
}

// cascades: each slice of the view is wrapped in a sphere, its center snapped to texels (no shimmering)
void computeLightSpaceMatrices(bool farToo) {
    glm::vec3 toLight = glm::normalize(lightDir);
    glm::vec3 up = fabs(toLight.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::mat4 lightView = glm::lookAt(toLight, glm::vec3(0.0f), up);
    float aspect = (float)sceneWidth / (float)glm::max(sceneHeight, 1);

    for (int i = 0; i < SHADOW_CASCADES; i++) {
        if (i == SHADOW_CASCADES - 1 && !farToo) continue;
        glm::mat4 slice = glm::perspective(glm::radians(FIELD_OF_VIEW), aspect, CASCADE_SPLITS[i], CASCADE_SPLITS[i + 1]);
        glm::mat4 toWorld = glm::inverse(slice * view);
        glm::vec3 corners[8];
        glm::vec3 center(0.0f);
        for (int c = 0; c < 8; c++) {
            glm::vec4 p = toWorld * glm::vec4((c & 1) ? 1.0f : -1.0f, (c & 2) ? 1.0f : -1.0f, (c & 4) ? 1.0f : -1.0f, 1.0f);
            corners[c] = glm::vec3(p) / p.w;
            center += corners[c] / 8.0f;
        }
        float radius = 0.0f;
        for (int c = 0; c < 8; c++) radius = glm::max(radius, glm::distance(center, corners[c]));
        radius = ceil(radius);

        glm::vec3 c = glm::vec3(lightView * glm::vec4(center, 1.0f));
        if (shadowCacheEnabled && i >= FIRST_CACHED_CASCADE) {
            // the cached cascades: the center snapped to coarse steps, the sphere grown to cover the snapping
            float step = CACHE_STEP * radius;
            c = glm::floor(c / step) * step + 0.5f * step;
            radius = ceil(radius + step);
        }
        float texel = 2.0f * radius / SHADOW_MAP_SIZE;
        c.x = floor(c.x / texel) * texel;
        c.y = floor(c.y / texel) * texel;
        glm::mat4 projection = glm::ortho(c.x - radius, c.x + radius, c.y - radius, c.y + radius,
                                          -(c.z + radius) - SHADOW_CASTER_RANGE, -(c.z - radius));
        lightSpaceMatrices[i] = projection * lightView;
        cascadeTexel[i] = texel;
        cascadeDepthRange[i] = 2.0f * radius + SHADOW_CASTER_RANGE;
    }
}

// pass 1: the scene from the sun / moon, depth only, once per cascade
void renderShadowMap() {
    if (!shadowsEnabled) return;
    static unsigned int frame = 0;
    bool farToo = frame++ % 2 == 0 || shadowCacheEnabled;   // without the cache: the farthest cascade every other frame
    computeLightSpaceMatrices(farToo);
    depthMapShader.useShaderProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    depthPass = true;
    for (int i = 0; i < SHADOW_CASCADES; i++) {
        if (i == SHADOW_CASCADES - 1 && !farToo) continue;
        depthMapShader.useShaderProgram();
        depthMapShader.setMat4("lightSpaceTrMatrix", lightSpaceMatrices[i]);
        depthPassMatrix = lightSpaceMatrices[i];
        if (shadowCacheEnabled && i >= FIRST_CACHED_CASCADE) {
            shadowTreesDynamic = i == FIRST_CACHED_CASCADE;   // their sway shows in the nearer cached cascade
            if (!cascadeCacheValid[i] || cachedCascade[i] != lightSpaceMatrices[i]) {
                renderStaticShadow(shadowCacheTexture, i);
                cachedCascade[i] = lightSpaceMatrices[i];
                cascadeCacheValid[i] = true;
            }
            renderCachedShadow(shadowCacheTexture, depthMapTexture, depthMapFBO, i, SHADOW_MAP_SIZE);
            shadowTreesDynamic = true;
            continue;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depthMapTexture, 0, i);
        glClear(GL_DEPTH_BUFFER_BIT);
        renderSceneObjects();
    }
    depthPass = false;
    applyViewMode();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

// pass 1b: the scene from each floodlight (perspective), depth only
void renderSpotShadowMaps() {
    if (!shadowsEnabled || !floodlightsOn) return;
    depthMapShader.useShaderProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
    glViewport(0, 0, SPOT_SHADOW_MAP_SIZE, SPOT_SHADOW_MAP_SIZE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    depthPass = true;
    spotShadowPass = true;
    for (size_t i = 0; i < SPOT_LIGHTS.size() && i < 4; i++) {
        const SpotLight& spot = SPOT_LIGHTS[i];
        glm::vec3 dir = glm::normalize(spot.target - spot.position);
        glm::vec3 up = fabs(dir.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::mat4 projection = glm::perspective(glm::radians(2.0f * SPOT_OUTER_ANGLE + 4.0f), 1.0f,
                                                SPOT_SHADOW_NEAR, SPOT_SHADOW_FAR);
        spotLightSpaceMatrices[i] = projection * glm::lookAt(spot.position, spot.target, up);

        depthMapShader.useShaderProgram();
        depthMapShader.setMat4("lightSpaceTrMatrix", spotLightSpaceMatrices[i]);
        depthPassMatrix = spotLightSpaceMatrices[i];
        if (shadowCacheEnabled) {
            // distances (what is near enough to cast a shadow) measured from the floodlight, which never moves;
            // its trees count as not moving
            passCameraOverride = true;
            passCameraPosition = spot.position;
            shadowTreesDynamic = false;
            if (!spotCacheValid) renderStaticShadow(spotCacheTexture, (int)i);
            renderCachedShadow(spotCacheTexture, spotShadowTexture, spotShadowFBO, (int)i, SPOT_SHADOW_MAP_SIZE);
            shadowTreesDynamic = true;
            passCameraOverride = false;
            continue;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spotShadowTexture, 0, (GLint)i);
        glClear(GL_DEPTH_BUFFER_BIT);
        renderSceneObjects();
    }
    if (shadowCacheEnabled) spotCacheValid = true;
    spotShadowPass = false;
    depthPass = false;
    applyViewMode();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

// the street lamps' shadows: the 4 lamps nearest to the camera each get a cube of 6 shadow maps (512 x 512,
// 4 to a layer of the floodlights' array). A lamp that becomes one of the 4 is drawn at once; besides, one
// lamp a frame is drawn again, so the people and cars moving under them move their shadows too
bool lampShadowsEnabled = true;
static glm::vec3 lampShadowSlots[LAMP_SHADOWS];
static bool lampSlotUsed[LAMP_SHADOWS] = {};
static glm::mat4 lampShadowMatrices[LAMP_SHADOWS * 6];
static int lampShadowRoundRobin = 0;
bool lampShadowPass = false;

static void renderLampCube(int slot) {
    const glm::vec3 axes[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    glm::mat4 projection = glm::perspective(glm::radians(90.0f), 1.0f, LAMP_SHADOW_NEAR, SQUARE_LAMP_RANGE);
    glm::vec3 light = lampShadowSlots[slot];
    passCameraOverride = true;
    passCameraPosition = light;
    for (int face = 0; face < 6; face++) {
        glm::vec3 up = fabs(axes[face].y) > 0.5f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        int index = slot * 6 + face;
        lampShadowMatrices[index] = projection * glm::lookAt(light, light + axes[face], up);
        int tile = index % 4, layer = 4 + index / 4;
        int x = (tile % 2) * LAMP_SHADOW_SIZE, y = (tile / 2) * LAMP_SHADOW_SIZE;
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spotShadowTexture, 0, layer);
        glViewport(x, y, LAMP_SHADOW_SIZE, LAMP_SHADOW_SIZE);
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, y, LAMP_SHADOW_SIZE, LAMP_SHADOW_SIZE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        depthMapShader.useShaderProgram();
        depthMapShader.setMat4("lightSpaceTrMatrix", lampShadowMatrices[index]);
        depthPassMatrix = lampShadowMatrices[index];
        renderSceneObjects();
    }
    passCameraOverride = false;
}

void renderLampShadowMaps() {
    if (!lampShadowsEnabled) return;   // switched off for a moment (the split screen): the maps stay as they are
    bool on = shadowsEnabled && nightMode && clusteredLightsEnabled && !allLamps.empty();
    if (!on) {
        for (bool& used : lampSlotUsed) used = false;
        return;
    }
    // the nearest lamps (within reach of the camera)
    glm::vec3 eye = cameraPosition();
    std::vector<std::pair<float, int>> near;
    for (int i = 0; i < (int)allLamps.size(); i++) {
        float d = glm::distance(eye, allLamps[i]);
        if (d < LAMP_SHADOW_DISTANCE) near.push_back({ d, i });
    }
    std::sort(near.begin(), near.end());
    if (near.size() > LAMP_SHADOWS) near.resize(LAMP_SHADOWS);
    bool keep[LAMP_SHADOWS] = {};
    std::vector<glm::vec3> fresh;
    for (const auto& n : near) {
        bool found = false;
        for (int s = 0; s < LAMP_SHADOWS; s++) {
            if (lampSlotUsed[s] && glm::distance(lampShadowSlots[s], allLamps[n.second]) < 0.01f) { keep[s] = true; found = true; }
        }
        if (!found) fresh.push_back(allLamps[n.second]);
    }
    for (int s = 0; s < LAMP_SHADOWS; s++) if (!keep[s]) lampSlotUsed[s] = false;

    depthMapShader.useShaderProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    depthPass = true;
    spotShadowPass = true;
    lampShadowPass = true;
    bool drawn = false;
    for (const glm::vec3& lamp : fresh) {   // the new ones, now
        for (int s = 0; s < LAMP_SHADOWS; s++) {
            if (lampSlotUsed[s]) continue;
            lampShadowSlots[s] = lamp;
            lampSlotUsed[s] = true;
            renderLampCube(s);
            drawn = true;
            break;
        }
    }
    if (!drawn) {   // one of the others, again
        for (int k = 0; k < LAMP_SHADOWS; k++) {
            int s = (lampShadowRoundRobin + k) % LAMP_SHADOWS;
            if (!lampSlotUsed[s]) continue;
            renderLampCube(s);
            lampShadowRoundRobin = s + 1;
            break;
        }
    }
    lampShadowPass = false;
    spotShadowPass = false;
    depthPass = false;
    applyViewMode();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

// the shadow maps (sun / moon cascades and floodlights) for the main shader
void bindShadowMaps() {
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4s("lightSpaceMatrices", SHADOW_CASCADES, &lightSpaceMatrices[0]);
    myBasicShader.setFloats("cascadeSplits", SHADOW_CASCADES + 1, CASCADE_SPLITS);
    myBasicShader.setFloats("cascadeTexel", SHADOW_CASCADES, cascadeTexel);
    myBasicShader.setFloats("cascadeDepthRange", SHADOW_CASCADES, cascadeDepthRange);
    myBasicShader.setInt("shadowsEnabled", shadowsEnabled);
    glActiveTexture(GL_TEXTURE0 + SHADOW_MAP_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depthMapTexture);
    myBasicShader.setInt("shadowMap", SHADOW_MAP_TEXTURE_UNIT);

    myBasicShader.setInt("softShadows", softShadowsEnabled);
    int spotShadows = (shadowsEnabled && floodlightsOn) ? (int)glm::min(SPOT_LIGHTS.size(), (size_t)4) : 0;
    myBasicShader.setInt("numSpotShadows", spotShadows);
    myBasicShader.setMat4s("spotLightSpace", 4, &spotLightSpaceMatrices[0]);
    myBasicShader.setVec2("spotShadowNearFar", glm::vec2(SPOT_SHADOW_NEAR, SPOT_SHADOW_FAR));
    glActiveTexture(GL_TEXTURE0 + SPOT_SHADOW_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowTexture);
    myBasicShader.setInt("spotShadowMaps", SPOT_SHADOW_TEXTURE_UNIT);
    glm::vec3 slots[LAMP_SHADOWS];
    int used = 0;
    for (int s = 0; s < LAMP_SHADOWS; s++) slots[s] = lampSlotUsed[s] ? lampShadowSlots[s] : glm::vec3(1e9f);
    for (bool u : lampSlotUsed) used += u ? 1 : 0;
    myBasicShader.setInt("numLampShadows", used > 0 && lampShadowsEnabled ? LAMP_SHADOWS : 0);
    myBasicShader.setVec3s("lampShadowPos", LAMP_SHADOWS, slots);
    myBasicShader.setMat4s("lampShadowSpace", LAMP_SHADOWS * 6, lampShadowMatrices);
    myBasicShader.setVec2("lampShadowNearFar", glm::vec2(LAMP_SHADOW_NEAR, SQUARE_LAMP_RANGE));
    glActiveTexture(GL_TEXTURE0);
}

// the cascades as small grayscale images for the UI (dark = close to the light)
void renderShadowPreview() {
    if (!showShadowMap || !shadowsEnabled) return;
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_DEPTH_TEST);
    shadowPreviewShader.useShaderProgram();
    shadowPreviewShader.setInt("shadowMaps", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depthMapTexture);
    glViewport(0, 0, SHADOW_PREVIEW_SIZE, SHADOW_PREVIEW_SIZE);
    glBindVertexArray(screenVAO);
    for (int i = 0; i < SHADOW_CASCADES; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, shadowPreviewFBO[i]);
        shadowPreviewShader.setInt("layer", i);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}
