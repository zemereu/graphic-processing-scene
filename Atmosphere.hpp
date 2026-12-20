#pragma once

#include "App.hpp"

// the sky computed from the sun's height (shaders/atmosphere.frag) into a small cubemap, used instead of
// the day sky photo; and the light that comes from all of the sky (image-based lighting): the sky's
// cubemaps projected onto 9 spherical harmonics, from which each normal gets its irradiance in one sum
extern bool proceduralSkyEnabled;
extern GLuint atmosphereCubemap;
const int ATMOSPHERE_SIZE = 128;   // per face
const float ATMOSPHERE_INTENSITY = 22.0f;

void initAtmosphere();
// drawn again when the sun has moved or the clouds have changed (or always, with force)
void updateAtmosphere(bool force = false);
// the irradiance of the whole sky now (day and night mixed by the daylight): 9 coefficients
void setSkyLightUniforms(gps::Shader& shader);
