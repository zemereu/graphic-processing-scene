#pragma once

#include "App.hpp"

extern bool collisionsEnabled;

void initColliders();
void updateColliders();
float groundHeight(float x, float z);
bool collides(const glm::vec3& center);
void moveCamera(gps::MOVE_DIRECTION direction, float distance);
