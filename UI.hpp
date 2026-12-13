#pragma once

#include "App.hpp"

extern bool showUI;

void initUI();
void renderUI();
void shutdownUI();
void showLoading(float progress, const char* what);
void showNotice(const std::string& text);   // a short note at the bottom of the screen (F5, photo mode...)
