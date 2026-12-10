#pragma once

#include "App.hpp"

extern bool firstMouse;
extern float yaw, pitch;

extern bool sceneReady;

void setWindowCallbacks();
void processMovement();
void processObjectTransform();
