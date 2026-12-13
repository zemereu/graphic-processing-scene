#pragma once

#include "App.hpp"

#include <vector>

// the tours: the path through the town, the landmarks (shots with cuts), two flights over the map
enum TourKind { TOUR_TOWN, TOUR_LANDMARKS, TOUR_FLY_NORTH_SOUTH, TOUR_FLY_EAST_WEST, TOUR_KINDS };
extern const char* TOUR_NAMES[TOUR_KINDS];
extern bool tourActive;
extern int tourKind;
extern bool shotsTour;
extern float tourTime;
extern float screenFade;
extern std::vector<float> tourKeyTimes;

void initTour();
void startTour(int kind);
float tourLength();
void stopTour();
void updateTour();
