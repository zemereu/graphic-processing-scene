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

extern bool reflectionsEnabled;
extern bool reflectionPass;
const float WATER_LEVEL = -2.0f;
const int REFLECTION_TEXTURE_UNIT = 9;

void initReflection();
void createReflectionBuffers(int width, int height);
void deleteReflectionBuffers();
void renderReflection();
void bindReflection();
