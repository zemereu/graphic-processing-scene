#pragma once

#include "App.hpp"

extern bool firstMouse;
extern float yaw, pitch;

// camera bookmarks: Ctrl + 1..9 keeps where the camera is, Shift + 1..9 goes back there (kept in settings.ini)
struct CameraBookmark {
    bool set = false;
    glm::vec3 position = glm::vec3(0.0f);
    float yaw = 0.0f, pitch = 0.0f;
};
const int BOOKMARKS = 9;
extern CameraBookmark bookmarks[BOOKMARKS];
void saveBookmark(int index);
void goToBookmark(int index);

extern bool sceneReady;

// photo mode (F4): the panel hidden, the camera free (no collisions), the scene stopped, depth of field
extern bool photoMode;
void togglePhotoMode();
extern bool minimapVisible;   // Tab

void setWindowCallbacks();
void processMovement();
void processObjectTransform();
