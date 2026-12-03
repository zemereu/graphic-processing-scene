// The sounds of the scene (sounds/*.wav, made by tools/sounds.py; played with miniaudio): loops of wind, rain, the
// town's traffic, birds by day and crickets at night, their volumes following the weather, the time of day and the
// traffic (each fades in and out); a thunder a moment after each lightning (the sound comes later than the flash).
// No audio device: no sound, the rest runs as usual.
#pragma once

#include "App.hpp"

extern bool soundEnabled;
void initSound();
void updateSound();   // every frame
void shutdownSound();
// the music of the camera tours: sounds/kletka.mp3 (not part of the project: put the song there), fades in when a
// tour starts, out when it stops; the other sounds are quieter meanwhile. No file: the tours run without music.
void startTourMusic();
void stopTourMusic();
