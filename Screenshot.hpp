#pragma once

#include <string>

// F2: the frame without the control panel, saved as a PNG in screenshots/ next to the exe
extern bool screenshotRequested;
extern std::string lastScreenshot;
extern double lastScreenshotTime;

void saveScreenshotIfRequested();
