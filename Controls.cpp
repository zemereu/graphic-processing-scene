#include "Controls.hpp"
#include "Screenshot.hpp"
#include "Collision.hpp"
#include "Tour.hpp"
#include "UI.hpp"
#include "Scene.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "Weather.hpp"
#include "PostProcess.hpp"
#include "imgui/imgui.h"

float cameraSpeed = 30.0f;
float cameraSprintFactor = 4.0f;

bool firstMouse = true;
double lastX, lastY;
float yaw = -90.0f, pitch = 0.0f;
CameraBookmark bookmarks[BOOKMARKS];

void saveBookmark(int index) {
    bookmarks[index] = { true, myCamera.getPosition(), yaw, pitch };
    showNotice("Camera kept as bookmark " + std::to_string(index + 1) + " (Shift + " + std::to_string(index + 1) + " to go back)");
}

void goToBookmark(int index) {
    if (!bookmarks[index].set) {
        showNotice("No bookmark " + std::to_string(index + 1) + " yet: Ctrl + " + std::to_string(index + 1) + " keeps one");
        return;
    }
    if (tourActive) stopTour();
    yaw = bookmarks[index].yaw;
    pitch = bookmarks[index].pitch;
    myCamera.setPosition(bookmarks[index].position);
    myCamera.rotate(pitch, yaw);
    uploadView();
    firstMouse = true;
    showNotice("Bookmark " + std::to_string(index + 1));
}
float mouseSensitivity = 0.1f;

const float OBJECT_MOVE_SPEED = 20.0f;   // meters per second
const float OBJECT_ROTATE_SPEED = 45.0f;   // degrees per second
const float OBJECT_SCALE_SPEED = 0.5f;   // +50% per second

bool sceneReady = false;

void windowResizeCallback(GLFWwindow* window, int width, int height) {
    fprintf(stdout, "Window resized! New width: %d , and height: %d\n", width, height);
    if (width == 0 || height == 0) return;   // window minimized
    firstMouse = true;

    int fbWidth, fbHeight;
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    myWindow.setWindowDimensions(WindowDimensions{ fbWidth, fbHeight });
    glViewport(0, 0, fbWidth, fbHeight);
    if (!sceneReady) return;
    createSceneFramebuffers(fbWidth, fbHeight);

    uploadProjection(fbWidth, fbHeight);
}

bool photoMode = false;
bool minimapVisible = false;
static bool photoSavedUI = true, photoSavedCollisions = true;

void togglePhotoMode() {
    photoMode = !photoMode;
    if (photoMode) {
        photoSavedUI = showUI;
        photoSavedCollisions = collisionsEnabled;
        showUI = false;
        collisionsEnabled = false;
        depthOfFieldEnabled = true;
    } else {
        showUI = photoSavedUI;
        collisionsEnabled = photoSavedCollisions;
        depthOfFieldEnabled = false;
    }
}

void keyboardCallback(GLFWwindow* window, int key, int scancode, int action, int mode) {
    if (key == GLFW_KEY_Q && action == GLFW_PRESS && !ImGui::GetIO().WantTextInput) { glfwSetWindowShouldClose(window, GL_TRUE); return; }
    if (!sceneReady) return;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) { toggleMenu(); return; }
    if (key == GLFW_KEY_F11 && action == GLFW_PRESS) { myWindow.toggleFullscreen(); return; }
    if (menuOpen) return;   // the menu has the mouse and the keys
    if (key == GLFW_KEY_F2 && action == GLFW_PRESS) { screenshotRequested = true; return; }   // not F12: Windows keeps it for the debugger
    if (key == GLFW_KEY_F3 && action == GLFW_PRESS) {
        debugView = (debugView + 1) % DEBUG_VIEWS;
        showNotice(std::string("Debug view: ") + DEBUG_VIEW_NAMES[debugView]);
        return;
    }
    if (key == GLFW_KEY_F4 && action == GLFW_PRESS) { togglePhotoMode(); return; }
    if (key == GLFW_KEY_F5 && action == GLFW_PRESS) {   // edit a shader, save, F5: no restart
        int failed = gps::Shader::reloadAll();
        forgetSentUniforms();
        invalidateShadowCache();
        showNotice(failed ? std::to_string(failed) + " shader(s) failed to compile: kept the old ones (see the console)"
                          : std::string("Shaders reloaded"));
        return;
    }
    if (key == GLFW_KEY_TAB && action == GLFW_PRESS) { minimapVisible = !minimapVisible; return; }
    if (photoMode && (action == GLFW_PRESS || action == GLFW_REPEAT)) {
        if (key == GLFW_KEY_MINUS) aperture = glm::max(aperture / 1.25f, 0.1f);
        if (key == GLFW_KEY_EQUAL) aperture = glm::min(aperture * 1.25f, 8.0f);
    }

    if (key == GLFW_KEY_M && action == GLFW_PRESS) {
        if (glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        else
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        firstMouse = true;
    }

    if (action == GLFW_PRESS && key >= GLFW_KEY_1 && key <= GLFW_KEY_9 && (mode & (GLFW_MOD_CONTROL | GLFW_MOD_SHIFT))) {
        if (mode & GLFW_MOD_CONTROL) saveBookmark(key - GLFW_KEY_1); else goToBookmark(key - GLFW_KEY_1);
        return;
    }
    if (action == GLFW_PRESS) {
        if (key == GLFW_KEY_1) { viewMode = VIEW_SOLID; applyViewMode(); }
        if (key == GLFW_KEY_2) { viewMode = VIEW_WIREFRAME; applyViewMode(); }
        if (key == GLFW_KEY_3) { viewMode = VIEW_POINTS; applyViewMode(); }
        if (key == GLFW_KEY_4) { flatShading = !flatShading; applyShadingMode(); }
        if (key == GLFW_KEY_H) showUI = !showUI;
        if (key == GLFW_KEY_N) toggleDayNight();
        if (key == GLFW_KEY_L) dayCycleRunning = !dayCycleRunning;
        if (key == GLFW_KEY_F) { fogEnabled = !fogEnabled; applyFog(); }
        if (key == GLFW_KEY_P) setRain(!rainEnabled);
        if (key == GLFW_KEY_K) setSnow(!snowEnabled);
        if (key == GLFW_KEY_C) collisionsEnabled = !collisionsEnabled;
        if (key == GLFW_KEY_V) trafficEnabled = !trafficEnabled;
        if (key == GLFW_KEY_O) shadowsEnabled = !shadowsEnabled;
        if (key == GLFW_KEY_B) {
            antialiasingEnabled = !antialiasingEnabled;
            createSceneFramebuffers(sceneWidth, sceneHeight);
        }
        if (key == GLFW_KEY_T) { if (tourActive) stopTour(); else startTour(TOUR_TOWN); }
        if (key == GLFW_KEY_Y) { if (tourActive) stopTour(); else startTour(TOUR_LANDMARKS); }
        if (key == GLFW_KEY_U) { if (tourActive) stopTour(); else startTour(TOUR_FLY_NORTH_SOUTH); }
        if (key == GLFW_KEY_I) { if (tourActive) stopTour(); else startTour(TOUR_FLY_EAST_WEST); }
        if (key == GLFW_KEY_G) {
            graphicsQuality = (graphicsQuality + 2) % 3;   // high -> medium -> low -> high
            applyGraphicsQuality();
        }
    }

    if (key >= 0 && key < 1024) {
        if (action == GLFW_PRESS) {
            pressedKeys[key] = true;
        }
        else if (action == GLFW_RELEASE) {
            pressedKeys[key] = false;
        }
    }
}

void mouseCallback(GLFWwindow* window, double xpos, double ypos) {
    if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) return;
    if (tourActive) return;

    if (firstMouse) {   // first event (start, resize, M, end of a tour): only remember where the cursor is
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
        return;
    }

    float xoffset = (float)(xpos - lastX) * mouseSensitivity;
    float yoffset = (float)(lastY - ypos) * mouseSensitivity;
    lastX = xpos;
    lastY = ypos;

    yaw += xoffset;
    pitch += yoffset;
    pitch = glm::clamp(pitch, -89.0f, 89.0f);

    myCamera.rotate(pitch, yaw);
    uploadView();
}

void setWindowCallbacks() {
    glfwSetWindowSizeCallback(myWindow.getWindow(), windowResizeCallback);
    glfwSetKeyCallback(myWindow.getWindow(), keyboardCallback);
    glfwSetCursorPosCallback(myWindow.getWindow(), mouseCallback);
    glfwSetInputMode(myWindow.getWindow(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
}

void processMovement() {
    if (tourActive || menuOpen) return;

    updateColliders();   // the building and the restaurant may have moved since the last frame

    float distance = cameraSpeed * deltaTime;
    if (pressedKeys[GLFW_KEY_LEFT_SHIFT]) {
        distance *= cameraSprintFactor;
    }

    if (pressedKeys[GLFW_KEY_W]) {
        moveCamera(gps::MOVE_FORWARD, distance);
        uploadView();
    }

    if (pressedKeys[GLFW_KEY_S]) {
        moveCamera(gps::MOVE_BACKWARD, distance);
        uploadView();
    }

    if (pressedKeys[GLFW_KEY_A]) {
        moveCamera(gps::MOVE_LEFT, distance);
        uploadView();
    }

    if (pressedKeys[GLFW_KEY_D]) {
        moveCamera(gps::MOVE_RIGHT, distance);
        uploadView();
    }
}

// arrows: move, comma / period: rotate, Z/X: scale, R: reset (Palatul Telefoanelor)
void processObjectTransform() {
    if (menuOpen) return;
    if (pressedKeys[GLFW_KEY_UP])    telefoanePos.z -= OBJECT_MOVE_SPEED * deltaTime;
    if (pressedKeys[GLFW_KEY_DOWN])  telefoanePos.z += OBJECT_MOVE_SPEED * deltaTime;
    if (pressedKeys[GLFW_KEY_LEFT])  telefoanePos.x -= OBJECT_MOVE_SPEED * deltaTime;
    if (pressedKeys[GLFW_KEY_RIGHT]) telefoanePos.x += OBJECT_MOVE_SPEED * deltaTime;

    if (pressedKeys[GLFW_KEY_COMMA]) telefoaneAngle += OBJECT_ROTATE_SPEED * deltaTime;
    if (pressedKeys[GLFW_KEY_PERIOD]) telefoaneAngle -= OBJECT_ROTATE_SPEED * deltaTime;

    if (pressedKeys[GLFW_KEY_X]) telefoaneScale *= 1.0f + OBJECT_SCALE_SPEED * deltaTime;
    if (pressedKeys[GLFW_KEY_Z]) telefoaneScale /= 1.0f + OBJECT_SCALE_SPEED * deltaTime;
    telefoaneScale = glm::clamp(telefoaneScale, 0.2f, 3.0f);

    if (pressedKeys[GLFW_KEY_R]) resetTelefoane();
}
