#pragma once

#include "App.hpp"

extern bool showUI;
extern bool menuOpen;   // Esc: the menu with the options

void initUI();
void renderUI();
void toggleMenu();
void shutdownUI();
void showLoading(float progress, const char* what);
void showNotice(const std::string& text);   // a short note at the bottom of the screen (F5, photo mode...)
