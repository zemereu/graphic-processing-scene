#pragma once

#include "App.hpp"

#include <vector>

extern bool tourActive;
extern bool shotsTour;
extern float tourTime;
extern float screenFade;
extern std::vector<float> tourKeyTimes;

void initTour();
void startTour(bool shots);
float tourLength();
void stopTour();
void updateTour();
