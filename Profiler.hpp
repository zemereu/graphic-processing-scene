#pragma once

// GPU time per pass, measured with timestamp queries, and the CPU time per frame; shown in the control panel
enum GpuPass {
    PASS_SHADOWS, PASS_REFLECTION, PASS_SCENE, PASS_GRASS, PASS_SKY_EFFECTS, PASS_RESOLVE,
    PASS_SSAO, PASS_SSGI, PASS_GOD_RAYS, PASS_LIGHT_BEAMS, PASS_BLOOM, PASS_EXPOSURE, PASS_TAA, PASS_MOTION_BLUR, PASS_TONE_MAP, PASS_UI,
    GPU_PASS_COUNT
};

extern const char* GPU_PASS_NAMES[GPU_PASS_COUNT];
extern bool profilerEnabled;
extern float gpuPassMs[GPU_PASS_COUNT];
extern float gpuFrameMs, cpuFrameMs;
extern int drawCallsLastFrame;   // glDrawElements calls (Mesh::Draw) in the last frame

void profilerBeginFrame();
void gpuMark(GpuPass pass);
void profilerEndFrame();
extern bool profilerPaused;   // the split screen's second picture is not timed
