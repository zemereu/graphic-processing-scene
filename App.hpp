// Shared state of the program: the window, the camera with its view / projection matrices, the frame time,
// the keys held down and the main shader (basic.vert / basic.frag).
// Every other module includes this header.
#pragma once

#include "Window.hpp"
#include "Shader.hpp"
#include "Camera.hpp"
#include "Model3D.hpp"

#include <glm/glm.hpp> //core glm functionality
#include <glm/gtc/matrix_transform.hpp> //glm extension for generating common transformation matrices
#include <glm/gtc/matrix_inverse.hpp> //glm extension for computing inverse matrices
#include <glm/gtc/type_ptr.hpp> //glm extension for accessing the internal data structure of glm types
#include <glm/gtc/constants.hpp> //glm::two_pi

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

// window
extern gps::Window myWindow;

// matrices
extern glm::mat4 view;
extern glm::mat4 projection;
// the perspective projection: vertical field of view, near and far planes
const float FIELD_OF_VIEW = 45.0f;   // degrees
const float NEAR_PLANE = 0.5f;       // meters
const float FAR_PLANE = 3000.0f;
// the projection for a window of this size, sent to the main shader
void uploadProjection(int width, int height);

// camera
extern gps::Camera myCamera;

// time
extern double lastFrameTime;
extern float deltaTime;   // seconds since the previous frame

// keyboard: true while the key is held down
extern GLboolean pressedKeys[1024];

// the main shader (basic.vert / basic.frag)
extern gps::Shader myBasicShader;

GLenum glCheckError_(const char* file, int line);
#define glCheckError() glCheckError_(__FILE__, __LINE__)

// render targets: a texture to draw into (no mipmaps, clamped at the edges) with its framebuffer; a depth
// renderbuffer added to a framebuffer (when the depth is only needed for the depth test); both deleted (0 = none)
void createTarget(GLuint& fbo, GLuint& texture, int width, int height, GLenum format, GLenum filter = GL_LINEAR);
void attachDepthBuffer(GLuint fbo, GLuint& renderbuffer, int width, int height);
void deleteTarget(GLuint& fbo, GLuint& texture);

// sends the camera's view matrix to the main shader
void uploadView();
// where the view matrix looks from (the translation of its inverse); in the reflection pass, the mirrored camera
glm::vec3 cameraPosition();
