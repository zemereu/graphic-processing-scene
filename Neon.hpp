#pragma once

#include "App.hpp"

// neon signs on the landmarks' roofs and facades (the letters: tools/neon_signs.py -> models/neon/):
// glass tubes, grey by day, glowing at night; some flicker, one has a letter that keeps going out
extern bool neonEnabled;
extern gps::Shader neonShader;

void initNeon();
void renderNeon();   // after the opaque scene, before the transparent things
