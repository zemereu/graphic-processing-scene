// Post-processing: what is done to the finished (resolved) image before it reaches the window. All in linear HDR
// colors:
//   bloom     glow around the brightest parts (lamps, lit windows, the sun), blurred at half resolution
// and finally, in screen.frag: the exposure (brighter at night), the tone mapping (HDR -> screen), the winter filter
// and the tours' fades.
#pragma once

#include "App.hpp"

extern bool bloomEnabled;
extern float gloomFilter;   // the "Russian winter" filter (screen.frag): 0 = off, 1 = full
extern gps::Shader bloomShader;

const float BLOOM_THRESHOLD = 1.0f;
const float BLOOM_STRENGTH = 0.6f;
const int BLOOM_BLUR_PASSES = 5;          // each = one horizontal + one vertical blur
const float EXPOSURE_DAY = 0.8f;          // the exposure follows the time of day: the night image is brought up a little
const float EXPOSURE_NIGHT = 1.0f;

void initPostProcess();                               // after initShaders()
void createPostProcessBuffers(int width, int height); // with the scene framebuffers (at every resize)
void deletePostProcessBuffers();
void renderPostProcess();   // after the resolve: the bloom (into its own texture)
void renderScreenQuad();    // the scene + bloom, exposed and tone mapped, over the whole window
