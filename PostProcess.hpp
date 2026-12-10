#pragma once

#include "App.hpp"

extern bool bloomEnabled, godRaysEnabled, ssaoEnabled, lightBeamsEnabled, autoExposureEnabled;
extern bool exposureSnap;
extern float gloomFilter;
extern gps::Shader bloomShader, godRaysShader, ssaoShader, volumetricShader, exposureShader;

const float BLOOM_THRESHOLD = 1.0f;
const float BLOOM_STRENGTH = 0.6f;
const int BLOOM_BLUR_PASSES = 5;
const float EXPOSURE = 0.8f;
const float EXPOSURE_KEY = 0.18f;
const float MIN_EXPOSURE = 0.5f;
const float MAX_EXPOSURE = 1.6f;
const int LIGHT_BEAM_STEPS = 64;
const float LIGHT_BEAM_DISTANCE = 320.0f;   // meters marched along each view ray
const int GOD_RAY_SAMPLES = 64;   // steps from each pixel towards the sun
const float GOD_RAYS_STRENGTH = 0.4f;
const int SSAO_SAMPLES = 16;
const float SSAO_RADIUS = 1.5f;   // meters around each point
const float SSAO_STRENGTH = 0.85f;

void initPostProcess();
void createPostProcessBuffers(int width, int height);
void deletePostProcessBuffers();
void renderPostProcess();
void renderScreenQuad();
