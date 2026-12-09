#pragma once

#include "App.hpp"

extern bool bloomEnabled;
extern float gloomFilter;
extern gps::Shader bloomShader;

const float BLOOM_THRESHOLD = 1.0f;
const float BLOOM_STRENGTH = 0.6f;
const int BLOOM_BLUR_PASSES = 5;
const float EXPOSURE_DAY = 0.8f;
const float EXPOSURE_NIGHT = 1.0f;

void initPostProcess();
void createPostProcessBuffers(int width, int height);
void deletePostProcessBuffers();
void renderPostProcess();
void renderScreenQuad();
