#include "Waves.hpp"
#include "Scene.hpp"
#include "Weather.hpp"
#include "Renderer.hpp"

#include <vector>

extern float frameTime;   // Renderer.cpp: the time of this frame, for the animated shaders

bool wavesEnabled = true;
gps::Shader waterShader;
static GLuint wavesVAO = 0, wavesVBO = 0;
static GLsizei wavesVertices = 0;
static GLint maxPatchVertices = 0;
static bool wavesReady = false;

// the patches over the same square as models/terrain/water.obj, with its height and texture mapping
void initWaves() {
    glGetIntegerv(GL_MAX_PATCH_VERTICES, &maxPatchVertices);
    waterShader.loadShader("shaders/water.vert", "shaders/water.tesc", "shaders/water.tese", "shaders/basic.frag");
    wavesReady = waterShader.shaderProgram != 0 && maxPatchVertices >= 4;
    if (!wavesReady) return;
    const float HALF = 1000.0f, Y = -1.5f, UV_SCALE = 1.0f / 18.0f;
    std::vector<float> data;
    float cell = 2.0f * HALF / WAVE_GRID;
    for (int j = 0; j < WAVE_GRID; j++) {
        for (int i = 0; i < WAVE_GRID; i++) {
            float x0 = -HALF + i * cell, z0 = HALF - j * cell;
            // a quad patch: (x0, z0), (x1, z0), (x1, z1), (x0, z1), counter-clockwise from above
            const float corners[4][2] = { { x0, z0 }, { x0 + cell, z0 }, { x0 + cell, z0 - cell }, { x0, z0 - cell } };
            for (const auto& c : corners) {
                data.insert(data.end(), { c[0], Y, c[1], 0.0f, 1.0f, 0.0f, c[0] * UV_SCALE, -c[1] * UV_SCALE });
            }
        }
    }
    wavesVertices = (GLsizei)(data.size() / 8);
    glGenVertexArrays(1, &wavesVAO);
    glGenBuffers(1, &wavesVBO);
    glBindVertexArray(wavesVAO);
    glBindBuffer(GL_ARRAY_BUFFER, wavesVBO);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
}

bool wavesActive() {
    return wavesEnabled && wavesReady;
}

void renderWaves(const glm::mat4& model) {
    GLint mainProgram = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &mainProgram);
    gps::Shader::copyUniforms((GLuint)mainProgram, waterShader.shaderProgram);   // also leaves it in use
    waterShader.setMat4("model", model);
    waterShader.setMat3("normalMatrix", glm::mat3(glm::inverseTranspose(view * model)));
    waterShader.setInt("surfaceMode", 2);
    waterShader.setInt("windowLights", 0);
    waterShader.setFloat("time", frameTime);
    waterShader.setVec3("cameraPosition", cameraPosition());
    waterShader.setFloat("maxTessellation", MAX_TESSELLATION);
    glm::vec2 wind = windVelocity();
    waterShader.setVec2("waveWind", glm::length(wind) > 1e-3f ? glm::normalize(wind) : glm::vec2(1.0f, 0.0f));
    waterShader.setFloat("waveStrength", glm::clamp(windSpeed / 12.0f, 0.0f, 1.0f));
    // the water's own textures (its normal map makes the small ripples on top of the waves)
    const std::vector<gps::Texture>& textures = water.GetTextures(0);
    for (GLuint i = 0; i < textures.size(); i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i].id);
        waterShader.setInt(textures[i].type, (int)i);
    }
    glActiveTexture(GL_TEXTURE0);
    waterShader.setFloat("materialRoughness", 0.05f);
    waterShader.setFloat("materialMetalness", 0.0f);
    waterShader.setInt("glass", 0);
    waterShader.setInt("paint", 0);
    waterShader.setInt("parallax", 0);
    waterShader.setInt("foliage", 0);
    waterShader.setInt("groundUse", 0);
    waterShader.setInt("interior", 0);
    waterShader.setInt("instanced", 0);
    glPatchParameteri(GL_PATCH_VERTICES, 4);
    glBindVertexArray(wavesVAO);
    glDrawArrays(GL_PATCHES, 0, wavesVertices);
    glBindVertexArray(0);
    glUseProgram((GLuint)mainProgram);
}
