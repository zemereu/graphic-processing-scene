#pragma once

#include "App.hpp"

// the lake with Gerstner waves: the flat water quad drawn instead as a grid of patches that the
// tessellation stages split by distance (shaders/water.tesc) and lift into waves (shaders/water.tese).
// The fragment shader is the main one (basic.frag), with all its state copied over each frame
extern bool wavesEnabled;
extern gps::Shader waterShader;
const int WAVE_GRID = 128;             // patches per side over the 2 km of the map (16 m each)
// a patch is split at most 16 times a side (1 m near the camera): some drivers (Mesa) break above ~20
const float MAX_TESSELLATION = 16.0f;

void initWaves();
bool wavesActive();
// draws the lake: called instead of the water model's meshes, with the main shader in use
void renderWaves(const glm::mat4& model);
