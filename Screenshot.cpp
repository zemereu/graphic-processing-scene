#include "Screenshot.hpp"
#include "App.hpp"
#include "stb_image_write.h"

#include <algorithm>
#include <ctime>
#include <thread>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

bool screenshotRequested = false;
std::string lastScreenshot;
double lastScreenshotTime = -100.0;

// called after the frame is drawn and before the panel: reads the window's pixels and writes the PNG
// on another thread, so the compression does not stall the frame
void saveScreenshotIfRequested() {
    if (!screenshotRequested) return;
    screenshotRequested = false;
    int width = 0, height = 0;
    glfwGetFramebufferSize(myWindow.getWindow(), &width, &height);
    if (width <= 0 || height <= 0) return;

    std::vector<unsigned char> pixels((size_t)width * height * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    size_t row = (size_t)width * 3;   // OpenGL's first row is the bottom one, a PNG's the top one
    for (int y = 0; y < height / 2; y++)
        std::swap_ranges(pixels.begin() + y * row, pixels.begin() + (y + 1) * row, pixels.begin() + (height - 1 - y) * row);

    std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
    _mkdir("screenshots");
#else
    localtime_r(&now, &local);
    mkdir("screenshots", 0755);
#endif
    char name[64];
    std::strftime(name, sizeof(name), "screenshots/scene_%Y-%m-%d_%H-%M-%S", &local);
    std::string path = std::string(name) + ".png";
    for (int i = 2; path == lastScreenshot; i++) path = std::string(name) + "_" + std::to_string(i) + ".png";   // several in one second
    lastScreenshot = path;
    lastScreenshotTime = glfwGetTime();

    std::thread([pixels = std::move(pixels), width, height, path]() {
        stbi_write_png(path.c_str(), width, height, 3, pixels.data(), width * 3);
    }).detach();
}
