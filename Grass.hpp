#pragma once

#include "App.hpp"

extern bool grassEnabled;
extern bool flowersEnabled;
extern bool grassMaskPass;
extern gps::Shader grassShader, grassMaskShader, tuftShader;

extern int grassGrid, tuftGrid;
const int GRASS_GRID = 512;
const float GRASS_SPACING = 0.2f;   // meters between blades -> a 102 m wide patch around the camera
const int TUFT_GRID = 400;
const float TUFT_SPACING = 1.0f;   // meters between tufts -> 200 m around the camera
const int GRASS_MAP_SIZE = 2048;   // the grass map covers the whole world (2 km): ~1 m per texel
const float WORLD_HALF_SIZE = 1000.0f;

void initGrass();
void renderGrass();
glm::mat4 grassMapMatrix();
