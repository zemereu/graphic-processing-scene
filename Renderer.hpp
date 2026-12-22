#pragma once

#include "App.hpp"

enum ViewMode { VIEW_SOLID = 0, VIEW_WIREFRAME = 1, VIEW_POINTS = 2 };
extern int viewMode;
extern bool flatShading;

extern bool antialiasingEnabled;
extern GLuint msaaFBO, msaaColorRBO, msaaDepthRBO;
extern GLuint resolveFBO, resolveTexture;
extern GLuint resolveDepthTexture;
extern int sceneWidth, sceneHeight;
extern gps::Shader screenShader;
extern GLuint screenVAO;

const float LOD_DISTANCE = 400.0f;   // meters from the camera to the nearest point of the model
// how far the trees are drawn (the 3D ones; the far forest is billboards) and cast shadows
const float TREE_DISTANCE = 900.0f;
const float TREE_SHADOW_DISTANCE = 500.0f;
// the 3D trees that stand in for the billboard forest of trees.obj (more of them: a shorter range)
const float FOREST_DISTANCE = 350.0f;
const float FOREST_SHADOW_DISTANCE = 220.0f;
const float REFLECTION_TREE_DISTANCE = 450.0f;
const float REFLECTION_DETAIL_DISTANCE = 250.0f;
const float PEDESTRIAN_SHADOW_DISTANCE = 100.0f;

// graphics quality
enum GraphicsQuality { QUALITY_LOW = 0, QUALITY_MEDIUM = 1, QUALITY_HIGH = 2 };
extern int graphicsQuality;
extern float drawDistanceScale;
void applyGraphicsQuality();

void initOpenGLState();
void initShaders();
void applyViewMode();
void applyShadingMode();
void createSceneFramebuffers(int width, int height);
void deleteSceneFramebuffers();
void renderSceneObjects();
void renderScene();
void renderFrame();

// performance switches (the panel's Performance section, saved in settings.ini)
extern bool meshCullingEnabled;      // the big models (town, terrain, forest) culled mesh by mesh
extern bool occlusionCullingEnabled; // tiles hidden behind what is in front of them are skipped
extern bool shadowCacheEnabled;      // what does not move is drawn into the shadow maps once (Lighting.cpp)
extern bool instancingEnabled;       // trees, cars, people, lamps: one draw per model
extern bool smallDetailLodEnabled;   // meshes that would cover a few pixels are skipped
extern int occludedTiles, testedTiles;

// what a shadow pass draws: everything, only what does not move (into the cache) or only what moves
enum ShadowContent { SHADOW_ALL = 0, SHADOW_STATIC = 1, SHADOW_DYNAMIC = 2 };
extern int shadowContent;
extern bool shadowTreesDynamic;      // the trees sway: in the near cascade they count as moving
extern bool passCameraOverride;      // the floodlights' shadows: distances measured from the floodlight
extern glm::vec3 passCameraPosition;

void forgetSentUniforms();
extern GLuint minimapTexture;   // the world from above, north up (Tab)
void renderMinimap();   // after F5 (Shader::reloadAll)
extern bool reflectionsEnabled;
extern bool ssrEnabled;   // screen-space reflections on wet ground and glass
extern bool parallaxEnabled;
extern bool specularAAEnabled;
extern bool contactShadowsEnabled;
extern bool translucencyEnabled;
extern bool triplanarEnabled;
extern bool windowRainEnabled;
extern bool causticsEnabled;   // light thrown up by the waves under the bridges   // drops and runs on the windows in the rain   // the terrain's cliffs textured from the sides too   // leaves and grass with the sun behind them   // short sun shadows from the previous frame's depth   // highlights widened where the normal changes faster than a pixel   // parallax occlusion mapping on the pavers and cobblestones
extern bool reflectionPass;
const float WATER_LEVEL = -2.0f;
const int REFLECTION_TEXTURE_UNIT = 9;

void initReflection();
void createReflectionBuffers(int width, int height);
void deleteReflectionBuffers();
void renderReflection();
void bindReflection();

// the headlights of the nearest cars at night (for their cones in the air: PostProcess.cpp)
extern std::vector<glm::vec3> carHeadPositions, carHeadDirections;
extern float frameTime;   // seconds, read once at the start of each frame: the same in all its passes
