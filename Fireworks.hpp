#pragma once

#include "App.hpp"

// fireworks over the square in front of Satu Mare palace at night: rockets with a trail of embers burst
// into spheres, rings, golden willows or crackling stars; each burst lights the town for a moment (basic
// lighting.glsl) and its bang comes as late as the sound takes to arrive (Sound.cpp)
extern bool fireworksEnabled;
extern gps::Shader fireworksShader;

const glm::vec3 FIREWORKS_SITE(0.0f, 0.0f, 165.0f);   // the middle of the launch area (x, z)
const float FIREWORKS_SITE_RADIUS = 25.0f;
const int MAX_FIREWORK_PARTICLES = 8000;
const int MAX_FIREWORK_LIGHTS = 4;   // the brightest bursts light the scene (lighting.glsl)

void initFireworks();
void updateFireworks();
void renderFireworks();
// the bursts now lighting the town: their positions and colors (already faded); returns how many
int fireworkLights(glm::vec3* positions, glm::vec3* colors);
// the bursts of this frame, for the sound (cleared by updateFireworks)
extern std::vector<glm::vec3> fireworkBursts;
