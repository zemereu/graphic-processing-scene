#pragma once

#include "App.hpp"

extern bool rainEnabled;
extern bool snowEnabled;
extern float windSpeed;
extern float windDirection;
glm::vec2 windDirectionVector();
glm::vec2 windVelocity();
extern gps::Shader rainShader;

extern float wetness;
const float WETTING_TIME = 20.0f;   // seconds
const float DRYING_TIME = 60.0f;

extern float snowCover;
const float SNOW_COVER_TIME = 40.0f;   // seconds
const float SNOW_MELT_TIME = 90.0f;
const float SNOW_FALL_SPEED = 1.5f;   // meters per second

// clouds that drift with the wind, in the sky and as shadows on the town (shaders/common/clouds.glsl)
extern bool cloudShadowsEnabled;
extern glm::vec2 cloudOffset;
extern bool volumetricCloudsEnabled;   // ray marched clouds in the sky (High); flat ones otherwise
const float CLOUD_SHADOW_STRENGTH = 0.65f;   // how much of the sunlight a cloud takes away
const float CLOUD_DRIFT = 4.0f;              // the clouds move this many times faster than the wind on the ground
float cloudCover();

extern bool lightningEnabled;
extern glm::vec3 flashDirection;
extern glm::vec3 flashColor;
extern float sinceStrike;
const float LIGHTNING_MIN_DELAY = 4.0f;   // seconds between strikes
const float LIGHTNING_MAX_DELAY = 12.0f;
const glm::vec3 LIGHTNING_COLOR(2.4f, 2.6f, 3.2f);

void initRain();
void updateWeather();
void setRain(bool on);
void setSnow(bool on);
void renderRain();
