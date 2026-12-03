#include "Smoke.hpp"
#include "Weather.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"
#include "Scene.hpp"

#include <random>
#include <algorithm>

bool smokeEnabled = true;
gps::Shader smokeShader;
GLuint smokeVAO = 0, smokeQuadVBO = 0, smokeSeedVBO = 0;
int smokeMaxParticles = 0;
static std::vector<glm::vec4> smokeSeeds;   // the puffs' seeds, kept to sort them every frame

// positions in the power plant model (models/power_plant), moved to where the plant stands
const std::vector<SmokeEmitter> SMOKE_EMITTERS = {
    // the ventilation stack (60 m): a thin grey plume
    { glm::vec3(-89.0f, 60.5f, -4.0f), 1.5f, 300, 25.0f, 4.0f, 3.0f, 26.0f,
      glm::vec3(0.62f, 0.62f, 0.64f), 0.35f },
    // the cooling tower (72 m, 26 m wide at the top): broad white steam
    { glm::vec3(225.0f, 72.0f, -15.0f), 18.0f, 400, 26.0f, 2.5f, 14.0f, 42.0f,
      glm::vec3(0.95f, 0.95f, 0.97f), 0.2f },
};

void initSmoke() {
    smokeShader.loadShader("shaders/smoke.vert", "shaders/smoke.frag");

    // one quad (triangle strip), drawn once per particle (instancing); each instance has its own random seed
    const float corners[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
    for (const SmokeEmitter& e : SMOKE_EMITTERS) smokeMaxParticles = glm::max(smokeMaxParticles, e.particles);
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> random01(0.0f, 1.0f);
    std::vector<glm::vec4>& seeds = smokeSeeds;
    for (int i = 0; i < smokeMaxParticles; i++) {
        seeds.push_back(glm::vec4(random01(rng), random01(rng), random01(rng), random01(rng)));
    }

    glGenVertexArrays(1, &smokeVAO);
    glBindVertexArray(smokeVAO);
    glGenBuffers(1, &smokeQuadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, smokeQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glGenBuffers(1, &smokeSeedVBO);
    glBindBuffer(GL_ARRAY_BUFFER, smokeSeedVBO);
    glBufferData(GL_ARRAY_BUFFER, seeds.size() * sizeof(glm::vec4), seeds.data(), GL_DYNAMIC_DRAW);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribDivisor(1, 1);   // one seed per particle, not per vertex
    glBindVertexArray(0);
}

// where a puff is now (its center): the same formula as smoke.vert
glm::vec3 smokePuffPosition(const SmokeEmitter& e, const glm::vec3& source, const glm::vec4& seed, float time,
                            const glm::vec2& wind) {
    float age = glm::fract(time / e.lifetime + seed.x);
    float t = age * e.lifetime;
    glm::vec2 start = (glm::vec2(seed.y, seed.z) * 2.0f - 1.0f) * e.radius;
    glm::vec3 p = source + glm::vec3(start.x, 0.0f, start.y);
    p.y += e.riseSpeed * t * (1.0f - 0.4f * age);
    p.x += wind.x * t * (0.3f + 0.7f * age);
    p.z += wind.y * t * (0.3f + 0.7f * age);
    p += glm::vec3(sin(t * 0.7f + seed.w * 20.0f), 0.3f * sin(t * 0.5f + seed.y * 10.0f),
                   cos(t * 0.6f + seed.y * 20.0f)) * e.endSize * 0.25f * age;
    return p;
}

void renderSmoke() {
    if (!smokeEnabled) return;
    smokeShader.useShaderProgram();
    smokeShader.setMat4("view", view);
    smokeShader.setMat4("projection", projection);
    float time = (float)glfwGetTime();
    smokeShader.setFloat("time", time);
    glm::vec2 wind = windVelocity();
    smokeShader.setVec2("wind", wind);
    smokeShader.setVec3("lightColor", lightColor);
    smokeShader.setFloat("dayFactor", dayFactor);
    smokeShader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    smokeShader.setInt("fogMode", fogMode);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);   // hidden by the buildings in front; among themselves the order decides (sorted below)
    glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    // transparent objects (Lab 12): drawn after the opaque ones, from the farthest to the nearest - the emitters,
    // then the puffs of each one - so each puff blends over the ones behind it
    glm::vec3 eye = cameraPosition();
    std::vector<int> emitters;
    std::vector<glm::vec3> sources;
    for (int k = 0; k < (int)SMOKE_EMITTERS.size(); k++) {
        emitters.push_back(k);
        sources.push_back(glm::vec3(placed(powerPlantPlace) * glm::vec4(SMOKE_EMITTERS[k].position, 1.0f)));
    }
    std::sort(emitters.begin(), emitters.end(), [&](int a, int b) {
        return glm::distance(sources[a], eye) > glm::distance(sources[b], eye);
    });
    std::vector<std::pair<float, int>> order;
    std::vector<glm::vec4> sorted;
    glBindVertexArray(smokeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, smokeSeedVBO);
    for (int k : emitters) {
        const SmokeEmitter& e = SMOKE_EMITTERS[k];
        const glm::vec3& source = sources[k];
        int n = glm::min(e.particles, smokeMaxParticles);
        order.clear();
        for (int i = 0; i < n; i++) {
            glm::vec3 p = smokePuffPosition(e, source, smokeSeeds[i], time, wind);
            order.push_back({ glm::dot(p - eye, p - eye), i });
        }
        std::sort(order.begin(), order.end(), [](const std::pair<float, int>& a, const std::pair<float, int>& b) {
            return a.first > b.first;
        });
        sorted.clear();
        for (const auto& o : order) sorted.push_back(smokeSeeds[o.second]);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sorted.size() * sizeof(glm::vec4), sorted.data());

        smokeShader.setVec3("source", source);
        smokeShader.setFloat("sourceRadius", e.radius);
        smokeShader.setFloat("lifetime", e.lifetime);
        smokeShader.setFloat("riseSpeed", e.riseSpeed);
        smokeShader.setFloat("startSize", e.startSize);
        smokeShader.setFloat("endSize", e.endSize);
        smokeShader.setVec3("smokeColor", e.color);
        smokeShader.setFloat("opacity", e.opacity);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n);
    }
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    applyViewMode();
}
