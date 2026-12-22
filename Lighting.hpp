#pragma once

#include "App.hpp"
#include "SkyBox.hpp"

extern glm::vec3 lightDir;
extern glm::vec3 lightColor;

extern float timeOfDay;
// the morning mist (fog.glsl: groundFogVisibility)
extern bool groundFogEnabled;
extern bool airplanesEnabled;   // airliners high in the sky (skybox.frag)
const float GROUND_FOG_DENSITY = 0.028f;   // per meter at its base, at its thickest
float groundFogAmount();
extern bool dayCycleRunning;
extern float dayCycleSpeed;   // hours of the scene per second
const float DEFAULT_DAY_CYCLE_SPEED = 0.1f;   // a day in 4 minutes
float timeLapseFactor();   // how much faster than the normal cycle: the clouds drift that much faster
const float DAY_TIME = 16.0f;
const float NIGHT_TIME = 22.0f;
const float LATITUDE = 45.0f;   // degrees: how high the sun gets at noon (90 - latitude)
extern float dayFactor;
extern float daySkyAngle, nightSkyAngle;
// the moon's phase: 0 new, 0.5 full; it moves on a day for each day of the cycle (auto)
enum Season { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER, SEASONS };
extern int season;
void applySeason();   // each frame: the shaders get it; a change redraws the cached shadows
extern float moonPhase;
extern bool moonPhaseAuto;
const float LUNAR_MONTH_DAYS = 29.53f;
glm::vec3 moonDirection();
float moonIllumination();   // the lit part of the disk, 0..1

extern bool windowsLit, nightMode, floodlightsOn;
const glm::vec3 SUN_COLOR(1.0f, 0.97f, 0.92f);
const glm::vec3 SUNSET_COLOR(1.0f, 0.5f, 0.25f);
const glm::vec3 MOON_COLOR(0.10f, 0.12f, 0.20f);
const glm::vec3 LAMP_COLOR(1.6f, 1.2f, 0.8f);
const glm::vec3 LAMP_GLOW(1.0f, 0.85f, 0.6f);
const float LAMP_LIGHT_HEIGHT = 7.3f;
// every street lamp lights the scene: a grid of the lamps that reach each cell (lamp_grid.glsl)
extern bool clusteredLightsEnabled;
const float LAMP_GRID_CELL = 16.0f;   // meters
const float LAMP_RANGE = 30.0f;       // a street lamp's light ends here
const float SQUARE_LAMP_RANGE = 75.0f;   // the big lamps of the squares (layout.txt) reach the facades
const int LAMP_GRID_TEXTURE_UNIT = 15;
void bindLampGrid(gps::Shader& shader);
int litLampCount();   // for the info: how many lamps light the scene
int nearestLamps(const glm::vec3& from, int n, glm::vec3* out);   // the lights of the n lamps nearest a point
// the broken street lamp: it flickers
extern bool brokenLampEnabled;
extern glm::vec3 brokenLamp;
extern float brokenLampLevel;
void updateBrokenLamp();
float lampLevel(const glm::vec3& light);   // 1, or the broken lamp's flicker
// the street lamps' shadows: cube maps for the 4 nearest lamps, in the floodlights' shadow array
extern bool lampShadowsEnabled;
extern bool lampShadowPass;   // drawing them: the lamp posts themselves are left out
const int LAMP_SHADOWS = 4;
const int LAMP_SHADOW_SIZE = 512;        // a face: a quarter of a 1024 layer
const int LAMP_SHADOW_LAYERS = LAMP_SHADOWS * 6 / 4;
const float LAMP_SHADOW_NEAR = 0.3f;
const float LAMP_SHADOW_DISTANCE = 70.0f;   // lamps farther from the camera have no shadows
void renderLampShadowMaps();
extern std::vector<glm::vec3> LAMP_POSITIONS;
// floodlights (spot lights) on the Administrative Palace, on at night
struct SpotLight {
    glm::vec3 position;
    glm::vec3 target;
};
extern std::vector<SpotLight> SPOT_LIGHTS;
const glm::vec3 SPOT_COLOR(3.75f, 3.75f, 4.1f);   // dimmer at the source, but it reaches farther (lighting.glsl)
const float SPOT_INNER_ANGLE = 10.0f;   // degrees: full intensity inside
const float SPOT_OUTER_ANGLE = 15.0f;   // degrees: fades out between inner and outer

const glm::vec3 DAY_SKY(0.7f, 0.7f, 0.7f);
const glm::vec3 NIGHT_SKY(0.02f, 0.03f, 0.06f);
extern bool fogEnabled;
extern float fogDensity;
// how the fog thickens with distance (Lab 12)
enum FogMode { FOG_LINEAR = 0, FOG_EXP = 1, FOG_EXP2 = 2 };
extern int fogMode;

void initUniforms();
glm::vec3 sunDirection(float hours);
void updateDayCycle();
void toggleDayNight();
void applyLighting();
void applyFog();

extern gps::Shader skyboxShader;
extern gps::SkyBox daySky, nightSky;
const int DAY_SKY_TEXTURE_UNIT = 6;
const int NIGHT_SKY_TEXTURE_UNIT = 7;
const float NIGHT_SKY_BRIGHTNESS = 0.14f;

void initSkybox();
void setSkyUniforms(gps::Shader& shader);
void bindSkyTexture();
void renderSkybox();

// cascaded shadow mapping (Lab 9) for the sun / moon
const int SHADOW_CASCADES = 3;
const int SHADOW_MAP_SIZE = 2048;
const float CASCADE_SPLITS[SHADOW_CASCADES + 1] = { 0.5f, 40.0f, 180.0f, 1000.0f };
const float SHADOW_CASTER_RANGE = 1500.0f;
extern bool shadowsEnabled;
extern bool showShadowMap;
extern GLuint depthMapFBO, depthMapTexture;
extern bool softShadowsEnabled;   // PCSS on the sun's shadows (High)
extern gps::Shader depthMapShader;
extern glm::mat4 lightSpaceMatrices[SHADOW_CASCADES];
extern GLuint shadowPreviewTexture[SHADOW_CASCADES];
extern bool depthPass;
extern glm::mat4 depthPassMatrix;
extern bool spotShadowPass;
const int SHADOW_MAP_TEXTURE_UNIT = 5;

// floodlight shadows
const int SPOT_SHADOW_MAP_SIZE = 1024;
const int SPOT_SHADOW_TEXTURE_UNIT = 8;
const float SPOT_SHADOW_NEAR = 0.5f;   // meters
const float SPOT_SHADOW_FAR = 400.0f;
extern GLuint spotShadowFBO, spotShadowTexture;
void invalidateShadowCache();   // after a change to what casts the shadows (the quality preset)
extern glm::mat4 spotLightSpaceMatrices[4];

void initShadowMap();
void computeLightSpaceMatrices(bool farToo = true);
void renderShadowMap();
void renderSpotShadowMaps();
void bindShadowMaps();
void renderShadowPreview();
