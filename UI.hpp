#pragma once

#include "App.hpp"

extern bool showUI;

void initUI();
void renderUI();
void shutdownUI();
void showLoading(float progress, const char* what);
