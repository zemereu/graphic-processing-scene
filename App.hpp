#pragma once

#include "Window.hpp"
#include "Shader.hpp"
#include "Camera.hpp"
#include "Model3D.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

extern gps::Window myWindow;

extern glm::mat4 view;
extern glm::mat4 projection;
// the perspective projection
const float FIELD_OF_VIEW = 45.0f;
const float NEAR_PLANE = 0.5f;   // meters, on the ground
const float FAR_PLANE = 4000.0f;
const float NEAR_PER_HEIGHT = 0.02f;   // higher up the near plane moves out: 8 m at 400 m above the ground
const float MAX_NEAR_PLANE = 10.0f;
extern float nearPlane;
void uploadProjection(int width, int height);

extern gps::Camera myCamera;

extern double lastFrameTime;
extern float deltaTime;

extern GLboolean pressedKeys[1024];

extern gps::Shader myBasicShader;

GLenum glCheckError_(const char* file, int line);
#define glCheckError() glCheckError_(__FILE__, __LINE__)

void createTarget(GLuint& fbo, GLuint& texture, int width, int height, GLenum format, GLenum filter = GL_LINEAR);
void attachDepthBuffer(GLuint fbo, GLuint& renderbuffer, int width, int height);
void deleteTarget(GLuint& fbo, GLuint& texture);

void uploadView();
glm::vec3 cameraPosition();
