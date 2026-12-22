#include "App.hpp"
#include "Scene.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "PostProcess.hpp"
#include "Weather.hpp"
#include "Grass.hpp"
#include "Smoke.hpp"
#include "Fireworks.hpp"
#include "Atmosphere.hpp"
#include "Waves.hpp"
#include "Benchmark.hpp"
#include "SnowTracks.hpp"
#include "Birds.hpp"
#include "Sound.hpp"
#include "Controls.hpp"
#include "Collision.hpp"
#include "Tour.hpp"
#include "UI.hpp"
#include "Profiler.hpp"
#include "Screenshot.hpp"
#include "Settings.hpp"
#include "Compare.hpp"

#ifdef _WIN32
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;   // laptops with two GPUs: run on the dedicated one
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
    initUI();   // first: it draws the loading screen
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
    initLeaves();
    initSmoke();
    initFireworks();
    initSnowTracks();
    initBirds();
    initShadowMap();
    initSkybox();
    glGenVertexArrays(1, &screenVAO);
    initAtmosphere();   // after the screen VAO: it draws the sky into its cubemap
    initWaves();
    createSceneFramebuffers(myWindow.getWindowDimensions().width, myWindow.getWindowDimensions().height);
    showLoading(0.96f, "grass");
    initGrass();   // draws the grass map once: needs the models and the shaders
    renderMinimap();
    initTraffic();
    initTour();
    initSound();
    loadSettings();
    showLoading(1.0f, "ready");
    sceneReady = true;

    glCheckError();
    lastFrameTime = glfwGetTime();
    // frame loop: the updates on the CPU, then the passes on the GPU
    while (!glfwWindowShouldClose(myWindow.getWindow())) {
        double now = glfwGetTime();
        deltaTime = (float)(now - lastFrameTime);
        lastFrameTime = now;
        profilerBeginFrame();

        processMovement();
        updateTour();
        updateBenchmark();
        processObjectTransform();
        if (!photoMode) {   // photo mode stops the scene (the wind and the water still move)
            updateAnimations();
            updateDayCycle();
            updateBrokenLamp();
            updateTrafficByHour();
            updateTraffic();
            updateBirds();
            updatePedestrians();
            updateFireworks();
            updateSnowTracks();
        }
        updateWeather();
        updateSound();
        if (compareActive) renderCompared();
        else renderFrame();
        saveScreenshotIfRequested();
        gpuMark(PASS_UI);
        renderUI();
        profilerEndFrame();

        glfwPollEvents();
        glfwSwapBuffers(myWindow.getWindow());

        glCheckError();
    }

    saveSettings();
    cleanup();

    return EXIT_SUCCESS;
}
