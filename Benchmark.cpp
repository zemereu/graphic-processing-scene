#include "Benchmark.hpp"
#include "Tour.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "PostProcess.hpp"
#include "Weather.hpp"
#include "UI.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>
#include <vector>

bool benchmarkRunning = false;
BenchmarkResult benchmarkResult;
static std::vector<float> frameMs;
static double passSum[GPU_PASS_COUNT];
static int passFrames = 0;
static int skipped = 0;
static bool cycleWasRunning = false, profilerWasOn = false;

static std::string settingsSummary() {
    std::ostringstream s;
    s << sceneWidth << "x" << sceneHeight << ", quality " << graphicsQuality << ", "
      << (antialiasingEnabled ? "MSAA " : "") << (taaEnabled ? "TAA " : "") << (fxaaEnabled ? "FXAA " : "")
      << (shadowsEnabled ? "shadows " : "") << (ssaoEnabled ? (gtaoEnabled ? "GTAO " : "SSAO ") : "")
      << (ssrEnabled ? "SSR " : "") << (volumetricCloudsEnabled ? "volumetric-clouds " : "")
      << "time " << (int)timeOfDay << ":" << (int)((timeOfDay - (int)timeOfDay) * 60.0f);
    return s.str();
}

void startBenchmark() {
    if (benchmarkRunning) return;
    benchmarkRunning = true;
    benchmarkResult = BenchmarkResult();
    frameMs.clear();
    for (double& p : passSum) p = 0.0;
    passFrames = 0;
    skipped = 0;
    cycleWasRunning = dayCycleRunning;
    profilerWasOn = profilerEnabled;
    dayCycleRunning = false;   // the same light all the way
    startTour(TOUR_TOWN);
    showNotice("Benchmark: the town tour, measured (Esc: the menu can stop it)");
}

static void finish() {
    benchmarkRunning = false;
    dayCycleRunning = cycleWasRunning;
    profilerEnabled = profilerWasOn;
    if (frameMs.size() < 60) {
        showNotice("Benchmark stopped: too short to measure");
        return;
    }
    BenchmarkResult& r = benchmarkResult;
    r.frames = (int)frameMs.size();
    double total = 0.0;
    for (float ms : frameMs) total += ms;
    r.seconds = (float)(total / 1000.0);
    r.averageMs = (float)(total / frameMs.size());
    r.averageFps = 1000.0f / r.averageMs;
    std::vector<float> sorted = frameMs;
    std::sort(sorted.begin(), sorted.end());
    r.worstMs = sorted.back();
    r.minFps = 1000.0f / r.worstMs;
    // the 1% low: the average of the slowest 1% of the frames, as FPS
    size_t worst = glm::max(sorted.size() / 100, (size_t)1);
    double slow = 0.0;
    for (size_t i = sorted.size() - worst; i < sorted.size(); i++) slow += sorted[i];
    r.lowFps = (float)(1000.0 / (slow / worst));
    for (int p = 0; p < GPU_PASS_COUNT; p++) r.passMs[p] = passFrames ? (float)(passSum[p] / passFrames) : 0.0f;
    r.summary = settingsSummary();
    r.ready = true;

    std::ofstream out("benchmark.txt", std::ios::app);
    if (out) {
        std::time_t now = std::time(nullptr);
        char date[32];
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &local);
        out << "== " << date << "  " << r.summary << "\n";
        out << "frames " << r.frames << " in " << r.seconds << " s: average " << r.averageFps
            << " FPS (" << r.averageMs << " ms), 1% low " << r.lowFps
            << " FPS, slowest frame " << r.worstMs << " ms\n";
        out << "GPU per pass (ms):";
        for (int p = 0; p < GPU_PASS_COUNT; p++)
            out << " " << GPU_PASS_NAMES[p] << " " << r.passMs[p] << ";";
        out << "\n\n";
    }
    showNotice("Benchmark done: " + std::to_string((int)(r.averageFps + 0.5f)) + " FPS on average (benchmark.txt)");
}

void updateBenchmark() {
    if (!benchmarkRunning) return;
    profilerEnabled = true;   // the GPU times of the passes
    if (!tourActive) {   // the tour ended (or was stopped)
        finish();
        return;
    }
    if (skipped < BENCHMARK_WARMUP_FRAMES) {
        skipped++;
        return;
    }
    frameMs.push_back(deltaTime * 1000.0f);
    for (int p = 0; p < GPU_PASS_COUNT; p++) passSum[p] += gpuPassMs[p];
    passFrames++;
}
