#include "Grass.hpp"
#include "Weather.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"

bool grassEnabled = true;
bool flowersEnabled = true;
int grassGrid = GRASS_GRID, tuftGrid = TUFT_GRID;
bool grassMaskPass = false;
gps::Shader grassShader, grassMaskShader, tuftShader;
GLuint grassMapFBO = 0, grassMapTexture = 0, grassMapDepthRBO = 0;
GLuint grassVAO = 0, grassVBO = 0;
GLuint tuftVAO = 0, tuftVBO = 0, tuftTexture = 0;
const int GRASS_MAP_TEXTURE_UNIT = 10;
const int GROUND_MAP_TEXTURE_UNIT = 14;   // the same map, kept bound for the water (basic.frag)

// world -> grass map
glm::mat4 grassMapMatrix() {
    glm::mat4 m(0.0f);
    m[0][0] = 1.0f / WORLD_HALF_SIZE;
    m[2][1] = 1.0f / WORLD_HALF_SIZE;
    m[1][2] = -1.0f / 300.0f;
    m[3][2] = 1.0f - 50.0f / 300.0f;
    m[3][3] = 1.0f;
    return m;
}

void initGrass() {
    grassShader.loadShader("shaders/grass.vert", "shaders/grass.frag");
    grassMaskShader.loadShader("shaders/grass_map.vert", "shaders/grass_map.frag");
    tuftShader.loadShader("shaders/grass_tuft.vert", "shaders/grass_tuft.frag");

    // the grass map: red = grass ground, green = height of the highest surface
    createTarget(grassMapFBO, grassMapTexture, GRASS_MAP_SIZE, GRASS_MAP_SIZE, GL_RG16F, GL_NEAREST);
    attachDepthBuffer(grassMapFBO, grassMapDepthRBO, GRASS_MAP_SIZE, GRASS_MAP_SIZE);

    glBindFramebuffer(GL_FRAMEBUFFER, grassMapFBO);
    glViewport(0, 0, GRASS_MAP_SIZE, GRASS_MAP_SIZE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    grassMaskShader.useShaderProgram();
    grassMaskShader.setMat4("mapMatrix", grassMapMatrix());
    depthPass = true;
    grassMaskPass = true;
    depthPassMatrix = grassMapMatrix();
    renderSceneObjects();
    grassMaskPass = false;
    depthPass = false;
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
    applyLighting();

    // the water reads the map's heights too: how deep it is (its color) and where it meets the shore (foam)
    glActiveTexture(GL_TEXTURE0 + GROUND_MAP_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, grassMapTexture);
    glActiveTexture(GL_TEXTURE0);
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("groundMap", GROUND_MAP_TEXTURE_UNIT);
    myBasicShader.setFloat("worldHalfSize", WORLD_HALF_SIZE);
    myBasicShader.setFloat("waterLevel", WATER_LEVEL);

    const float blade[] = { -1.0f, 0.0f,  1.0f, 0.0f,  -0.8f, 0.4f,  0.8f, 0.4f,  -0.5f, 0.75f,  0.5f, 0.75f,  0.0f, 1.0f };
    glGenVertexArrays(1, &grassVAO);
    glBindVertexArray(grassVAO);
    glGenBuffers(1, &grassVBO);
    glBindBuffer(GL_ARRAY_BUFFER, grassVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(blade), blade, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    float tuft[2 * 6 * 3];
    const float corners[6][2] = { {-1, 0}, {1, 0}, {1, 1}, {-1, 0}, {1, 1}, {-1, 1} };
    for (int q = 0; q < 2; q++) {
        for (int k = 0; k < 6; k++) {
            tuft[(q * 6 + k) * 3 + 0] = corners[k][0];
            tuft[(q * 6 + k) * 3 + 1] = corners[k][1];
            tuft[(q * 6 + k) * 3 + 2] = (float)q;
        }
    }
    glGenVertexArrays(1, &tuftVAO);
    glBindVertexArray(tuftVAO);
    glGenBuffers(1, &tuftVBO);
    glBindBuffer(GL_ARRAY_BUFFER, tuftVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(tuft), tuft, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    int width, height, channels;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load("models/grass/tufts.png", &width, &height, &channels, 4);
    stbi_set_flip_vertically_on_load(false);
    if (!data) {
        std::cerr << "Could not load models/grass/tufts.png" << std::endl;
        return;
    }
    glGenTextures(1, &tuftTexture);
    glBindTexture(GL_TEXTURE_2D, tuftTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(data);
}

// the uniforms the blades and the tufts share
static void setGrassUniforms(gps::Shader& shader, int grid, float spacing) {
    glm::vec3 cameraPos = cameraPosition();
    shader.setMat4("view", view);
    shader.setMat4("projection", projection);
    shader.setVec3("cameraPos", cameraPos);
    shader.setFloat("time", (float)glfwGetTime());
    glm::vec2 wind = windVelocity();
    shader.setVec2("wind", wind);
    shader.setInt("grid", grid);
    shader.setFloat("spacing", spacing);
    shader.setFloat("worldHalfSize", WORLD_HALF_SIZE);
    shader.setFloat("snowCover", snowCover);
    shader.setVec3("lightDir", glm::normalize(lightDir));
    shader.setVec3("lightColor", lightColor);
    shader.setVec2("cloudOffset", cloudOffset);
    shader.setFloat("cloudCover", cloudCover());
    shader.setFloat("cloudOvercast", overcast);
    glm::vec3 ambient = glm::mix(glm::vec3(0.02f, 0.02f, 0.035f), glm::vec3(0.11f, 0.13f, 0.17f), dayFactor);
    shader.setVec3("ambientColor", ambient);
    std::vector<glm::vec3> lamps;
    for (const glm::vec3& base : LAMP_POSITIONS) lamps.push_back(base + glm::vec3(0.0f, LAMP_LIGHT_HEIGHT, 0.0f));
    shader.setInt("numPointLights", nightMode ? (GLint)glm::min(lamps.size(), (size_t)16) : 0);
    bindLampGrid(shader);
    shader.setInt("translucencyEnabled", translucencyEnabled);
    shader.setInt("season", season);
    shader.setVec3s("pointLightPos", (int)lamps.size(), &lamps[0]);
    shader.setVec3("pointLightColor", LAMP_COLOR);
    shader.setInt("shadowsEnabled", shadowsEnabled);
    shader.setInt("shadowMap", SHADOW_MAP_TEXTURE_UNIT);
    shader.setMat4s("lightSpaceMatrices", SHADOW_CASCADES, &lightSpaceMatrices[0]);
    shader.setFloats("cascadeSplits", SHADOW_CASCADES + 1, CASCADE_SPLITS);
    glActiveTexture(GL_TEXTURE0 + GRASS_MAP_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, grassMapTexture);
    shader.setInt("grassMap", GRASS_MAP_TEXTURE_UNIT);
    glActiveTexture(GL_TEXTURE0);
}

// the fog on the grass
void setGrassFog(gps::Shader& shader) {
    shader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    shader.setInt("fogMode", fogMode);
    shader.setInt("daySky", DAY_SKY_TEXTURE_UNIT);
    shader.setInt("nightSky", NIGHT_SKY_TEXTURE_UNIT);
    shader.setFloat("nightSkyBrightness", NIGHT_SKY_BRIGHTNESS);
    setSkyUniforms(shader);
}

void renderGrass() {
    if (!grassEnabled || snowCover >= 0.99f) return;
    glDisable(GL_CULL_FACE);

    grassShader.useShaderProgram();
    setGrassUniforms(grassShader, grassGrid, GRASS_SPACING);
    setGrassFog(grassShader);
    glBindVertexArray(grassVAO);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 7, grassGrid * grassGrid);

    if (tuftTexture != 0) {
        tuftShader.useShaderProgram();
        setGrassUniforms(tuftShader, tuftGrid, TUFT_SPACING);
        setGrassFog(tuftShader);
        tuftShader.setFloat("bladeRadius", 0.5f * grassGrid * GRASS_SPACING);
        tuftShader.setInt("flowersEnabled", flowersEnabled);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tuftTexture);
        tuftShader.setInt("tuftTexture", 0);
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);   // smooth edges with MSAA, no sorting
        glEnable(GL_SAMPLE_ALPHA_TO_ONE);
        glBindVertexArray(tuftVAO);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 12, tuftGrid * tuftGrid);
        glDisable(GL_SAMPLE_ALPHA_TO_ONE);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}
