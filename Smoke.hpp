#pragma once

#include "App.hpp"

struct SmokeEmitter {
    glm::vec3 position;
    float radius;
    int particles;
    float lifetime;
    float riseSpeed;
    float startSize, endSize;
    glm::vec3 color;
    float opacity;
};

extern bool smokeEnabled;
extern const std::vector<SmokeEmitter> SMOKE_EMITTERS;
extern gps::Shader smokeShader;

void initSmoke();
void renderSmoke();
