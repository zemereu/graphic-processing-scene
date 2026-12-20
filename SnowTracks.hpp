#pragma once

#include "App.hpp"

// tracks in the snow: where the people walk and the cars drive, the snow is trodden down. A map over the
// world (2048 x 2048, about a meter a texel) keeps, for each spot, when it was last stepped on (in "snowfall
// time", which only runs while it snows) and that something was: the fresh snow fills the tracks in again
// over a couple of minutes of snowfall, and without new snow they stay (weather.glsl)
extern bool snowTracksEnabled;
const int SNOW_TRACK_SIZE = 2048;
const int SNOW_TRACK_TEXTURE_UNIT = 4;   // free in the main shader (the meshes use 0-3)

void initSnowTracks();
void updateSnowTracks();
void bindSnowTracks();
