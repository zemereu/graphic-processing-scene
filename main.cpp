#include "App.hpp"
#include "Scene.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "PostProcess.hpp"
#include "Weather.hpp"
#include "Grass.hpp"
#include "Smoke.hpp"
#include "Birds.hpp"
#include "Sound.hpp"
#include "Controls.hpp"
#include "Collision.hpp"
#include "Tour.hpp"
#include "UI.hpp"

#ifdef _WIN32
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

void initOpenGLWindow() {
    myWindow.Create(1280, 720, "Soviet Town");
}

void cleanup() {
    glDeleteFramebuffers(1, &depthMapFBO);
    glDeleteTextures(1, &depthMapTexture);
    deleteSceneFramebuffers();
    shutdownSound();
    shutdownUI();
    myWindow.Delete();
}

int main(int argc, const char* argv[]) {

    try {
        initOpenGLWindow();
    }
    catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }

    initOpenGLState();
    setWindowCallbacks();
    initUI();
    initModels();
    showLoading(0.86f, "collisions, traffic");
    initColliders();
    loadTraffic("models/city/traffic.txt");
    loadTrolleyRoute("models/trolleybus/route.txt");
    showLoading(0.88f, "shaders");
    initShaders();
    initPostProcess();
    initReflection();
    initUniforms();
    showLoading(0.92f, "rain, smoke, birds, shadows, sky");
    initRain();
    initSmoke();
    initBirds();
    initShadowMap();
    initSkybox();
    glGenVertexArrays(1, &screenVAO);
    createSceneFramebuffers(myWindow.getWindowDimensions().width, myWindow.getWindowDimensions().height);
    showLoading(0.96f, "grass");
    initGrass();
    initTraffic();
    initTour();
    initSound();
    showLoading(1.0f, "ready");
    sceneReady = true;

    glCheckError();
    lastFrameTime = glfwGetTime();
    while (!glfwWindowShouldClose(myWindow.getWindow())) {
        double now = glfwGetTime();
        deltaTime = (float)(now - lastFrameTime);
        lastFrameTime = now;

        processMovement();
        updateTour();
        processObjectTransform();
        updateAnimations();
        updateDayCycle();
        updateWeather();
        updateTraffic();
        updateBirds();
        updatePedestrians();
        updateSound();
        renderFrame();
        renderUI();

        glfwPollEvents();
        glfwSwapBuffers(myWindow.getWindow());

        glCheckError();
    }

    cleanup();

    return EXIT_SUCCESS;
}
