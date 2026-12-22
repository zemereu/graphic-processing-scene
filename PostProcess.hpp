#pragma once

#include "App.hpp"

extern bool bloomEnabled, godRaysEnabled, ssaoEnabled, lightBeamsEnabled, autoExposureEnabled;
extern bool exposureSnap;
extern float gloomFilter;
extern gps::Shader bloomShader, godRaysShader, ssaoShader, volumetricShader, exposureShader;

const float BLOOM_THRESHOLD = 1.0f;
const float BLOOM_STRENGTH = 0.6f;
const int BLOOM_BLUR_PASSES = 5;
const float EXPOSURE = 0.8f;
const float EXPOSURE_KEY = 0.18f;
const float MIN_EXPOSURE = 0.5f;
const float MAX_EXPOSURE = 1.6f;
const int LIGHT_BEAM_STEPS = 64;
const float LIGHT_BEAM_DISTANCE = 320.0f;   // meters marched along each view ray
const int GOD_RAY_SAMPLES = 64;   // steps from each pixel towards the sun
const float GOD_RAYS_STRENGTH = 0.4f;
const int SSAO_SAMPLES = 16;
const float SSAO_RADIUS = 1.5f;   // meters around each point
const float SSAO_STRENGTH = 0.85f;
const float SSGI_RADIUS = 5.0f;     // meters: how far the bounced light comes from
const float SSGI_STRENGTH = 1.4f;

// the finish: antialiasing after the tone mapping (FXAA, cheaper than MSAA), sharpening (CAS), lens flare;
// the photo mode's depth of field; the debug views (UI.cpp)
extern bool fxaaEnabled, sharpenEnabled, lensFlareEnabled, depthOfFieldEnabled;
extern float sharpness, aperture;
extern int debugView;
const int DEBUG_VIEWS = 9;
extern const char* DEBUG_VIEW_NAMES[DEBUG_VIEWS];

// temporal antialiasing (the projection moves by a fraction of a pixel each frame, the frames are blended)
// and camera motion blur (a shutter of MOTION_BLUR_SHUTTER seconds)
extern bool taaEnabled, motionBlurEnabled;
extern bool lightConesEnabled;   // the cones of the street lamps and the headlights in the air
// the split screen (Compare.cpp): a TAA history for each half
void useTemporalHistory(int set);
extern bool taaHistoryHold;
extern bool ssgiEnabled;   // screen-space global illumination: the light bounced off what is on the screen
extern bool gtaoEnabled;   // the ambient occlusion as GTAO (horizons in slices) instead of hemisphere samples
extern gps::Shader taaShader, motionBlurShader;
const float MOTION_BLUR_SHUTTER = 1.0f / 120.0f;
bool taaActive();
glm::vec2 taaJitter();

// the finish: a color grade (3D lookup table), vignette, chromatic aberration, dirt on the lens
enum ColorGrade { GRADE_NONE, GRADE_FILM, GRADE_COLD, GRADE_FADED, COLOR_GRADES };
extern int colorGrade;
extern const char* COLOR_GRADE_NAMES[COLOR_GRADES];
extern bool vignetteEnabled, chromaticAberrationEnabled, lensDirtEnabled;
const float VIGNETTE_STRENGTH = 0.28f;
const float CHROMATIC_ABERRATION = 0.0022f;   // of the screen, at the corners
const float LENS_DIRT_STRENGTH = 2.5f;
extern bool heatHazeEnabled;
extern bool lensRainEnabled;   // raindrops on the camera's lens while it rains   // the air shimmers above the chimneys and far away on hot days
const float HEAT_PLUME_HEIGHT = 45.0f;   // meters of shimmering air above a chimney

void initPostProcess();
void createPostProcessBuffers(int width, int height);
void deletePostProcessBuffers();
void renderPostProcess();
void renderScreenQuad();
