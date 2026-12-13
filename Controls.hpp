#pragma once

#include "App.hpp"

extern bool firstMouse;
extern float yaw, pitch;

extern bool sceneReady;

// photo mode (F4): the panel hidden, the camera free (no collisions), the scene stopped, depth of field
extern bool photoMode;
void togglePhotoMode();
extern bool minimapVisible;   // Tab

void setWindowCallbacks();
void processMovement();
void processObjectTransform();
