#include "Weather.hpp"
#include "Lighting.hpp"
#include "Collision.hpp"
#include "Scene.hpp"
#include <algorithm>

#include <random>

const int RAIN_DROPS = 20000;
const float RAIN_FALL_SPEED = 25.0f;   // meters per second
const float RAIN_AREA_SIZE = 80.0f;   // the rain box around the camera, meters
const float RAIN_AREA_HEIGHT = 40.0f;
const float RAIN_DROP_LENGTH = 0.8f;
bool rainEnabled = false;
bool snowEnabled = false;
float wetness = 0.0f;
float overcast = 0.0f;
float precipitation = 0.0f;
float snowCover = 0.0f;
bool lightningEnabled = true;
glm::vec3 flashDirection(0.0f, 1.0f, 0.0f);
glm::vec3 flashColor(0.0f);
float nextStrike = 3.0f;
float sinceStrike = 1000.0f;
std::mt19937 lightningRng(7);
float windSpeed = 6.0f;   // meters per second
float windDirection = 30.0f;   // degrees, 0 = blowing towards +X
gps::Shader rainShader;
GLuint rainVAO, rainVBO;

// leaves blown by the wind (shaders/leaves.vert): more of them the stronger the wind, none in rain or snow
bool leavesEnabled = true;
const int LEAVES = 3000;
const float LEAVES_AREA = 70.0f;   // meters around the camera
static gps::Shader leavesShader;
// autumn: leaves falling from the trees near the camera (shaders/falling_leaves.vert)
bool fallingLeavesEnabled = true;
const int FALLING_LEAVES = 2500;
const int FALLING_LEAF_TREES = 32;
const float FALLING_LEAF_DISTANCE = 90.0f;
static gps::Shader fallingLeavesShader;
static GLuint fallingLeavesVAO = 0, fallingLeavesVBO = 0;
static GLuint leavesVAO = 0, leavesVBO = 0;

bool cloudShadowsEnabled = true;
glm::vec2 cloudOffset(0.0f);
bool volumetricCloudsEnabled = true;

// overcast: the cloud shadows darker, the sun weaker
float cloudCover() {
    return cloudShadowsEnabled ? glm::mix(CLOUD_SHADOW_STRENGTH, 0.85f, overcast) : 0.0f;
}

static float approach(float value, float target, float seconds) {
    float step = deltaTime / seconds;
    return value + glm::clamp(target - value, -step, step);
}

void skipWeatherTransition() {
    overcast = precipitation = (rainEnabled || snowEnabled) ? 1.0f : 0.0f;
}

glm::vec2 windDirectionVector() {
    return glm::vec2(cos(glm::radians(windDirection)), sin(glm::radians(windDirection)));
}

glm::vec2 windVelocity() {
    return windSpeed * windDirectionVector();
}

void initLeaves() {
    leavesShader.loadShader("shaders/leaves.vert", "shaders/leaves.frag");
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> random01(0.0f, 1.0f);
    std::vector<glm::vec4> seeds;
    for (int i = 0; i < LEAVES; i++) seeds.push_back(glm::vec4(random01(rng), random01(rng), random01(rng), (float)i));
    glGenVertexArrays(1, &leavesVAO);
    glBindVertexArray(leavesVAO);
    glGenBuffers(1, &leavesVBO);
    glBindBuffer(GL_ARRAY_BUFFER, leavesVBO);
    glBufferData(GL_ARRAY_BUFFER, seeds.size() * sizeof(glm::vec4), seeds.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), (GLvoid*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    fallingLeavesShader.loadShader("shaders/falling_leaves.vert", "shaders/leaves.frag");
    seeds.clear();
    for (int i = 0; i < FALLING_LEAVES; i++) seeds.push_back(glm::vec4(random01(rng), random01(rng), random01(rng), (float)i));
    glGenVertexArrays(1, &fallingLeavesVAO);
    glBindVertexArray(fallingLeavesVAO);
    glGenBuffers(1, &fallingLeavesVBO);
    glBindBuffer(GL_ARRAY_BUFFER, fallingLeavesVBO);
    glBufferData(GL_ARRAY_BUFFER, seeds.size() * sizeof(glm::vec4), seeds.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), (GLvoid*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

static void renderFallingLeaves() {
    if (!fallingLeavesEnabled || season != SEASON_AUTUMN || !fallingLeavesVAO || leafyTrees.empty()) return;
    glm::vec3 camera = cameraPosition();
    // the nearest leafy trees (sorted again twice a second: the camera moves slowly)
    static std::vector<int> nearest;
    static float sortedAt = -10.0f;
    static glm::vec3 sortedFrom(1e9f);
    float now = (float)glfwGetTime();
    if (now - sortedAt > 0.5f || glm::distance(camera, sortedFrom) > 20.0f) {
        std::vector<std::pair<float, int>> byDistance;
        for (int i = 0; i < (int)leafyTrees.size(); i++) {
            float d = glm::distance(glm::vec2(camera.x, camera.z), glm::vec2(leafyTrees[i].crown.x, leafyTrees[i].crown.z));
            if (d < FALLING_LEAF_DISTANCE) byDistance.push_back({ d, i });
        }
        std::sort(byDistance.begin(), byDistance.end());
        nearest.clear();
        for (int i = 0; i < (int)byDistance.size() && i < FALLING_LEAF_TREES; i++) nearest.push_back(byDistance[i].second);
        sortedAt = now;
        sortedFrom = camera;
    }
    if (nearest.empty()) return;
    // a leaf keeps its tree: the trees go in a fixed order (by index), not by distance
    std::vector<int> trees = nearest;
    std::sort(trees.begin(), trees.end());
    glm::vec4 crowns[FALLING_LEAF_TREES];
    float grounds[FALLING_LEAF_TREES];
    for (int i = 0; i < (int)trees.size(); i++) {
        const LeafyTree& t = leafyTrees[trees[i]];
        crowns[i] = glm::vec4(t.crown, t.radius);
        grounds[i] = t.ground;
    }
    // a few even when it is calm, many in a gale; fewer while it rains
    float amount = (0.25f + 0.75f * glm::smoothstep(1.0f, 12.0f, windSpeed)) * (1.0f - 0.5f * precipitation);
    fallingLeavesShader.useShaderProgram();
    fallingLeavesShader.setMat4("view", view);
    fallingLeavesShader.setMat4("projection", projection);
    fallingLeavesShader.setFloat("time", (float)glfwGetTime());
    fallingLeavesShader.setVec2("wind", windVelocity());
    fallingLeavesShader.setFloat("count", amount * FALLING_LEAVES);
    fallingLeavesShader.setInt("numTrees", (int)trees.size());
    glUniform4fv(glGetUniformLocation(fallingLeavesShader.shaderProgram, "treeCrown"), (GLsizei)trees.size(), &crowns[0].x);
    glUniform1fv(glGetUniformLocation(fallingLeavesShader.shaderProgram, "treeGround"), (GLsizei)trees.size(), grounds);
    fallingLeavesShader.setFloat("areaSize", 2.0f * FALLING_LEAF_DISTANCE + 60.0f);
    fallingLeavesShader.setVec3("lightLevel", 0.25f * glm::vec3(0.6f, 0.65f, 0.75f) + 0.75f * lightColor * dayFactor);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glBindVertexArray(fallingLeavesVAO);
    glDrawArrays(GL_POINTS, 0, FALLING_LEAVES);
    glBindVertexArray(0);
    glDisable(GL_PROGRAM_POINT_SIZE);
}

void renderLeaves() {
    renderFallingLeaves();
    // from a breeze (3 m/s) up to all of them in a storm (15 m/s); they settle when it rains or snows
    float amount = glm::smoothstep(3.0f, 15.0f, windSpeed) * (1.0f - precipitation);
    if (!leavesEnabled || amount <= 0.0f || !leavesVAO) return;
    glm::vec3 camera = cameraPosition();
    leavesShader.useShaderProgram();
    leavesShader.setMat4("view", view);
    leavesShader.setMat4("projection", projection);
    leavesShader.setVec3("cameraPos", camera);
    leavesShader.setFloat("time", (float)glfwGetTime());
    leavesShader.setVec2("wind", windVelocity());
    leavesShader.setFloat("areaSize", LEAVES_AREA);
    leavesShader.setFloat("groundLevel", groundHeight(camera.x, camera.z));
    leavesShader.setFloat("count", amount * LEAVES);
    leavesShader.setVec3("lightLevel", 0.25f * glm::vec3(0.6f, 0.65f, 0.75f) + 0.75f * lightColor * dayFactor);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glBindVertexArray(leavesVAO);
    glDrawArrays(GL_POINTS, 0, LEAVES);
    glBindVertexArray(0);
    glDisable(GL_PROGRAM_POINT_SIZE);
}

void initRain() {
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> random01(0.0f, 1.0f);
    std::vector<glm::vec4> vertices;
    for (int i = 0; i < RAIN_DROPS; i++) {
        glm::vec3 seed(random01(rng), random01(rng), random01(rng));
        vertices.push_back(glm::vec4(seed, 0.0f));
        vertices.push_back(glm::vec4(seed, 1.0f));
    }

    glGenVertexArrays(1, &rainVAO);
    glBindVertexArray(rainVAO);
    glGenBuffers(1, &rainVBO);
    glBindBuffer(GL_ARRAY_BUFFER, rainVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec4), vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), (GLvoid*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

float flashIntensity(float t) {
    float f = exp(-t / 0.05f);
    if (t > 0.12f) f += 0.6f * exp(-(t - 0.12f) / 0.06f);
    if (t > 0.30f) f += 0.8f * exp(-(t - 0.30f) / 0.10f);
    return t < 1.5f ? f : 0.0f;
}

// a rainbow: after the rain, while the drops are still in the air (the ground still wet) and the sky has
// opened again to let the sun through
float rainbowStrength() {
    if (rainEnabled || snowEnabled) return 0.0f;
    return glm::smoothstep(0.1f, 0.45f, wetness) * (1.0f - glm::smoothstep(0.35f, 0.75f, overcast));
}

void updateWeather() {
    bool falling = rainEnabled || snowEnabled;
    overcast = approach(overcast, falling ? 1.0f : 0.0f, OVERCAST_TIME);
    // the drops start once the sky has darkened, and stop before it clears
    precipitation = approach(precipitation, falling ? glm::smoothstep(0.4f, 0.9f, overcast) : 0.0f, PRECIPITATION_TIME);
    if (rainEnabled) {
        wetness = glm::min(wetness + precipitation * deltaTime / WETTING_TIME, 1.0f);
    } else {
        wetness = glm::max(wetness - deltaTime / DRYING_TIME, 0.0f);
    }
    if (snowEnabled) {
        snowCover = glm::min(snowCover + precipitation * deltaTime / SNOW_COVER_TIME, 1.0f);
    } else {
        snowCover = glm::max(snowCover - deltaTime / SNOW_MELT_TIME, 0.0f);
    }
    myBasicShader.useShaderProgram();
    myBasicShader.setFloat("wetness", wetness);
    myBasicShader.setFloat("snowCover", snowCover);
    myBasicShader.setFloat("rainAmount", rainEnabled ? precipitation : 0.0f);
    cloudOffset += windVelocity() * CLOUD_DRIFT * deltaTime * timeLapseFactor();
    myBasicShader.setVec2("cloudOffset", cloudOffset);
    myBasicShader.setFloat("cloudCover", cloudCover());
    myBasicShader.setFloat("cloudOvercast", overcast);

    std::uniform_real_distribution<float> random01(0.0f, 1.0f);
    sinceStrike += deltaTime;
    if (rainEnabled && lightningEnabled && precipitation > 0.6f) {
        nextStrike -= deltaTime;
        if (nextStrike <= 0.0f) {
            nextStrike = glm::mix(LIGHTNING_MIN_DELAY, LIGHTNING_MAX_DELAY, random01(lightningRng));
            sinceStrike = 0.0f;
            float azimuth = glm::two_pi<float>() * random01(lightningRng);
            float elevation = glm::radians(glm::mix(25.0f, 60.0f, random01(lightningRng)));
            flashDirection = glm::vec3(cos(elevation) * cos(azimuth), sin(elevation), cos(elevation) * sin(azimuth));
        }
    }
    flashColor = LIGHTNING_COLOR * flashIntensity(sinceStrike);
}

void setRain(bool on) {
    rainEnabled = on;
    if (on) snowEnabled = false;
}

void setSnow(bool on) {
    snowEnabled = on;
    if (on) rainEnabled = false;
}

void renderRain() {
    int drops = (int)(RAIN_DROPS * precipitation);
    if ((!rainEnabled && !snowEnabled) || drops == 0) return;
    bool snow = snowEnabled;

    rainShader.useShaderProgram();
    glm::vec3 cameraPos = cameraPosition();
    glm::vec2 wind = windVelocity();
    glm::vec4 color = nightMode ? glm::vec4(0.45f, 0.5f, 0.6f, 0.35f) : glm::vec4(0.8f, 0.85f, 0.9f, 0.45f);
    if (snow) {
        color = nightMode ? glm::vec4(0.55f, 0.57f, 0.62f, 0.8f) : glm::vec4(0.95f, 0.96f, 1.0f, 0.9f);
    }

    rainShader.setMat4("view", view);
    rainShader.setMat4("projection", projection);
    rainShader.setVec3("cameraPos", cameraPos);
    rainShader.setFloat("time", (float)glfwGetTime());
    rainShader.setFloat("fallSpeed", snow ? SNOW_FALL_SPEED : RAIN_FALL_SPEED);
    rainShader.setInt("snow", snow);
    rainShader.setVec2("wind", wind);
    rainShader.setFloat("areaSize", RAIN_AREA_SIZE);
    rainShader.setFloat("areaHeight", RAIN_AREA_HEIGHT);
    rainShader.setFloat("dropLength", RAIN_DROP_LENGTH);
    rainShader.setVec4("rainColor", color);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);   // tested against the scene's depth, but drops don't hide each other
    glBindVertexArray(rainVAO);
    if (snow) {
        glEnable(GL_PROGRAM_POINT_SIZE);   // the vertex shader sets each flake's size
        glDrawArrays(GL_POINTS, 0, drops * 2);
        glDisable(GL_PROGRAM_POINT_SIZE);
    } else {
        glDrawArrays(GL_LINES, 0, drops * 2);
    }
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}
