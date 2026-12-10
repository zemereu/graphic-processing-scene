#pragma once

#include "App.hpp"

struct Bird {
    glm::vec3 position;
    glm::vec3 velocity;
    float phase;
    float flap;
    int flock;
};

extern bool birdsEnabled;
extern std::vector<Bird> birds;
extern gps::Shader birdShader;

const int BIRD_FLOCKS = 3;
const int BIRDS_PER_FLOCK = 40;
const float BIRD_MIN_SPEED = 7.0f;
const float BIRD_MAX_SPEED = 13.0f;
const float BIRD_NEIGHBOUR_RADIUS = 12.0f;
const float BIRD_SEPARATION_RADIUS = 3.0f;
const float BIRD_GROUND_CLEARANCE = 20.0f;   // meters: lower than this above the ground, they climb
const float BIRD_LOOK_AHEAD = 10.0f;   // meters: a building there, they climb and turn aside
const float BIRD_MAX_ACCELERATION = 25.0f;

void initBirds();
void updateBirds();
void renderBirds();
