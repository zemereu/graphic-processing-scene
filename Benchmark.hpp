#pragma once

#include "App.hpp"
#include "Profiler.hpp"

#include <string>

// the benchmark: the town tour (always the same path) with the settings of now; the frame times and the GPU
// time of each pass are collected, and at the end the average FPS, the 1% low, the slowest frame and the
// passes are shown and added to benchmark.txt next to the exe
struct BenchmarkResult {
    bool ready = false;
    int frames = 0;
    float seconds = 0.0f;
    float averageFps = 0.0f, lowFps = 0.0f, minFps = 0.0f;
    float averageMs = 0.0f, worstMs = 0.0f;
    float passMs[GPU_PASS_COUNT] = {};
    std::string summary;   // the settings it ran with
};

extern bool benchmarkRunning;
extern BenchmarkResult benchmarkResult;
const int BENCHMARK_WARMUP_FRAMES = 30;   // the first frames (shaders, caches) are not counted

void startBenchmark();
void updateBenchmark();   // each frame, after the frame time is known
