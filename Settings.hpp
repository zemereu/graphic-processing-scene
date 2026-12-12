#pragma once

// the control panel's settings and the camera, written to settings.ini next to the exe when the program
// closes and read back when it starts (delete the file to go back to the defaults)
void loadSettings();
void saveSettings();
