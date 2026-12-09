#include "Lighting.hpp"
#include "Renderer.hpp"
#include "Weather.hpp"
#include "stb_image.h"

#include <cfloat>

glm::vec3 lightDir;
glm::vec3 lightColor;

float timeOfDay = DAY_TIME;
bool dayCycleRunning = false;
float dayCycleSpeed = 0.1f;
float dayFactor = 1.0f;
float daySkyAngle = 0.0f, nightSkyAngle = 0.0f;
bool windowsLit = false, nightMode = false, floodlightsOn = false;
std::vector<glm::vec3> LAMP_POSITIONS = {
    {-60.0f, 0.0f, 130.0f}, {-20.0f, 0.0f, 130.0f}, {20.0f, 0.0f, 130.0f}, {60.0f, 0.0f, 130.0f},
    {-60.0f, 0.0f, 170.0f}, {-20.0f, 0.0f, 170.0f}, {20.0f, 0.0f, 170.0f}, {60.0f, 0.0f, 170.0f},
    {-195.0f, 0.0f, 175.0f}, {-145.0f, 0.0f, 175.0f},
    {-455.0f, 0.0f, 186.0f}, {-385.0f, 0.0f, 186.0f},
    {89.1f, 0.4f, 186.0f}, {110.9f, 0.4f, 206.0f}, {84.0f, 0.3f, 35.06f}, {116.0f, 0.3f, 39.08f},
};
std::vector<SpotLight> SPOT_LIGHTS = {
    {{-5.0f, 15.3f, 86.0f}, {0.0f, 60.0f, 70.0f}},
    {{5.0f, 15.3f, 86.0f},  {0.0f, 60.0f, 70.0f}},
    {{25.0f, 15.3f, 86.0f}, {13.0f, 40.0f, 68.0f}},
};

bool fogEnabled = true;
int fogMode = FOG_EXP2;
float fogDensity = 0.0012f;

void initUniforms() {
    myBasicShader.useShaderProgram();
    myBasicShader.setFloat("ditherKeep", 1.0f);

    view = myCamera.getViewMatrix();
    myBasicShader.setMat4("view", view);

    uploadProjection(myWindow.getWindowDimensions().width, myWindow.getWindowDimensions().height);

    std::vector<glm::vec3> lightPositions;
    for (const glm::vec3& base : LAMP_POSITIONS) {
        lightPositions.push_back(base + glm::vec3(0.0f, LAMP_LIGHT_HEIGHT, 0.0f));
    }
    myBasicShader.setVec3s("pointLightPos", (int)lightPositions.size(), &lightPositions[0]);
    myBasicShader.setVec3("pointLightColor", LAMP_COLOR);

    std::vector<glm::vec3> spotPositions, spotDirections;
    for (const SpotLight& spot : SPOT_LIGHTS) {
        spotPositions.push_back(spot.position);
        spotDirections.push_back(glm::normalize(spot.target - spot.position));
    }
    myBasicShader.setVec3s("spotLightPos", (int)spotPositions.size(), &spotPositions[0]);
    myBasicShader.setVec3s("spotLightDir", (int)spotDirections.size(), &spotDirections[0]);
    myBasicShader.setVec3("spotLightColor", SPOT_COLOR);
    myBasicShader.setFloat("spotCutOff", cos(glm::radians(SPOT_INNER_ANGLE)));
    myBasicShader.setFloat("spotOuterCutOff", cos(glm::radians(SPOT_OUTER_ANGLE)));

    myBasicShader.setInt("flatShading", flatShading);

    applyFog();

    updateDayCycle();
    applyLighting();
}

glm::vec3 sunDirection(float hours) {
    float hourAngle = glm::radians((hours - 12.0f) * 15.0f);
    float latitude = glm::radians(LATITUDE);
    return glm::vec3(sin(latitude) * cos(hourAngle), cos(latitude) * cos(hourAngle), sin(hourAngle));
}

void updateDayCycle() {
    if (dayCycleRunning) {
        timeOfDay = fmod(timeOfDay + dayCycleSpeed * deltaTime, 24.0f);
    }
    glm::vec3 sun = sunDirection(timeOfDay);
    glm::vec3 moon = -sun;

    dayFactor = glm::smoothstep(-0.15f, 0.05f, sun.y);

    lightDir = sun.y > 0.0f ? sun : moon;
    float sunStrength = glm::smoothstep(-0.05f, 0.25f, sun.y);
    glm::vec3 sunColor = glm::mix(SUNSET_COLOR, SUN_COLOR, glm::smoothstep(0.0f, 0.45f, sun.y));
    lightColor = glm::mix(MOON_COLOR, sunColor, sunStrength);

    daySkyAngle = atan2(sun.x, sun.z);
    nightSkyAngle = atan2(moon.x, moon.z);

    myBasicShader.useShaderProgram();
    myBasicShader.setVec3("lightDir", lightDir);
    myBasicShader.setVec3("lightColor", lightColor);

    bool windows = dayFactor < 0.85f, lamps = dayFactor < 0.6f, floodlights = dayFactor < 0.4f;
    if (windows != windowsLit || lamps != nightMode || floodlights != floodlightsOn) {
        windowsLit = windows;
        nightMode = lamps;
        floodlightsOn = floodlights;
        applyLighting();
    }
}

void toggleDayNight() {
    timeOfDay = dayFactor > 0.5f ? NIGHT_TIME : DAY_TIME;
    updateDayCycle();
}

void applyLighting() {
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("numPointLights", nightMode ? (GLint)LAMP_POSITIONS.size() : 0);
    myBasicShader.setInt("numSpotLights", floodlightsOn ? (GLint)SPOT_LIGHTS.size() : 0);
    glm::vec3 sky = nightMode ? NIGHT_SKY : DAY_SKY;
    glClearColor(sky.r, sky.g, sky.b, 1.0f);
}

void applyFog() {
    myBasicShader.useShaderProgram();
    myBasicShader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    myBasicShader.setInt("fogMode", fogMode);
}

gps::Shader skyboxShader;
gps::SkyBox daySky, nightSky;

std::vector<std::string> skyFaces(const std::string& folder) {
    std::vector<std::string> faces;
    for (const char* face : { "right", "left", "top", "bottom", "back", "front" })
        faces.push_back(folder + "/" + face + ".jpg");
    return faces;
}

void initSkybox() {
    skyboxShader.loadShader("shaders/skybox.vert", "shaders/skybox.frag");
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    daySky.Load(skyFaces("models/skybox/day"));
    nightSky.Load(skyFaces("models/skybox/night"));

    for (gps::Shader* shader : { &skyboxShader, &myBasicShader }) {
        shader->useShaderProgram();
        shader->setInt("daySky", DAY_SKY_TEXTURE_UNIT);
        shader->setInt("nightSky", NIGHT_SKY_TEXTURE_UNIT);
        shader->setFloat("nightSkyBrightness", NIGHT_SKY_BRIGHTNESS);
    }
}

void setSkyUniforms(gps::Shader& shader) {
    shader.setFloat("daylight", dayFactor);
    shader.setFloat("daySkyAngle", daySkyAngle);
    shader.setFloat("nightSkyAngle", nightSkyAngle);
    shader.setVec3("sunDirection", sunDirection(timeOfDay));
    shader.setVec3("flashDirection", flashDirection);
    shader.setVec3("flashColor", flashColor);
    glActiveTexture(GL_TEXTURE0 + DAY_SKY_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, daySky.GetTextureId());
    glActiveTexture(GL_TEXTURE0 + NIGHT_SKY_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, nightSky.GetTextureId());
    glActiveTexture(GL_TEXTURE0);
}

void bindSkyTexture() {
    myBasicShader.useShaderProgram();
    setSkyUniforms(myBasicShader);
}

void renderSkybox() {
    skyboxShader.useShaderProgram();
    skyboxShader.setFloat("fogDensity", fogEnabled ? fogDensity : 0.0f);
    setSkyUniforms(skyboxShader);
    daySky.Draw(skyboxShader, view, projection);
    applyViewMode();
}

bool shadowsEnabled = true;
bool showShadowMap = false;
GLuint depthMapFBO = 0, depthMapTexture = 0;
gps::Shader depthMapShader;
glm::mat4 lightSpaceMatrix(1.0f);
float shadowTexel = 0.0f;
float shadowDepthRange = 1.0f;
gps::Shader shadowPreviewShader;
GLuint shadowPreviewFBO = 0, shadowPreviewTexture = 0;
const int SHADOW_PREVIEW_SIZE = 256;
bool depthPass = false; 
glm::mat4 depthPassMatrix;
bool spotShadowPass = false;
GLuint spotShadowFBO = 0, spotShadowTexture = 0;
glm::mat4 spotLightSpaceMatrices[4];

void initShadowMap() {
    glGenTextures(1, &depthMapTexture);
    glBindTexture(GL_TEXTURE_2D, depthMapTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &depthMapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthMapTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The shadow map framebuffer is incomplete" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glGenTextures(1, &spotShadowTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, SPOT_SHADOW_MAP_SIZE, SPOT_SHADOW_MAP_SIZE, 4, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glGenFramebuffers(1, &spotShadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spotShadowTexture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The floodlight shadow framebuffer is incomplete" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    shadowPreviewShader.loadShader("shaders/screen.vert", "shaders/shadow_preview.frag");
    createTarget(shadowPreviewFBO, shadowPreviewTexture, SHADOW_PREVIEW_SIZE, SHADOW_PREVIEW_SIZE, GL_RGBA8);
}

void computeLightSpaceMatrix() {
    glm::vec3 toLight = glm::normalize(lightDir);
    glm::vec3 up = fabs(toLight.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::mat4 lightView = glm::lookAt(toLight, glm::vec3(0.0f), up);

    glm::vec3 front = myCamera.getFrontDirection();
    glm::vec3 ahead = glm::length(glm::vec2(front.x, front.z)) > 0.01f
        ? glm::normalize(glm::vec3(front.x, 0.0f, front.z)) : glm::vec3(0.0f);
    glm::vec3 center = cameraPosition() + ahead * (0.5f * SHADOW_HALF_SIZE);

    float radius = SHADOW_HALF_SIZE;
    glm::vec3 c = glm::vec3(lightView * glm::vec4(center, 1.0f));
    float texel = 2.0f * radius / SHADOW_MAP_SIZE;
    c.x = floor(c.x / texel) * texel;
    c.y = floor(c.y / texel) * texel;
    glm::mat4 projection = glm::ortho(c.x - radius, c.x + radius, c.y - radius, c.y + radius,
                                      -(c.z + radius) - SHADOW_CASTER_RANGE, -(c.z - radius));
    lightSpaceMatrix = projection * lightView;
    shadowTexel = texel;
    shadowDepthRange = 2.0f * radius + SHADOW_CASTER_RANGE;
}

void renderShadowMap() {
    if (!shadowsEnabled) return;
    computeLightSpaceMatrix();
    depthMapShader.useShaderProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, depthMapFBO);
    glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); 
    glClear(GL_DEPTH_BUFFER_BIT);
    depthMapShader.setMat4("lightSpaceTrMatrix", lightSpaceMatrix);
    depthPassMatrix = lightSpaceMatrix; 
    depthPass = true;
    renderSceneObjects();
    depthPass = false;
    applyViewMode();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

void renderSpotShadowMaps() {
    if (!shadowsEnabled || !floodlightsOn) return;
    depthMapShader.useShaderProgram();
    glBindFramebuffer(GL_FRAMEBUFFER, spotShadowFBO);
    glViewport(0, 0, SPOT_SHADOW_MAP_SIZE, SPOT_SHADOW_MAP_SIZE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    depthPass = true;
    spotShadowPass = true;
    for (size_t i = 0; i < SPOT_LIGHTS.size() && i < 4; i++) {
        const SpotLight& spot = SPOT_LIGHTS[i];
        glm::vec3 dir = glm::normalize(spot.target - spot.position);
        glm::vec3 up = fabs(dir.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::mat4 projection = glm::perspective(glm::radians(2.0f * SPOT_OUTER_ANGLE + 4.0f), 1.0f,
                                                SPOT_SHADOW_NEAR, SPOT_SHADOW_FAR);
        spotLightSpaceMatrices[i] = projection * glm::lookAt(spot.position, spot.target, up);

        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, spotShadowTexture, 0, (GLint)i);
        glClear(GL_DEPTH_BUFFER_BIT);
        depthMapShader.setMat4("lightSpaceTrMatrix", spotLightSpaceMatrices[i]);
        depthPassMatrix = spotLightSpaceMatrices[i];
        renderSceneObjects();
    }
    spotShadowPass = false;
    depthPass = false;
    applyViewMode();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

void bindShadowMaps() {
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
    myBasicShader.setFloat("shadowTexel", shadowTexel);
    myBasicShader.setFloat("shadowDepthRange", shadowDepthRange);
    myBasicShader.setInt("shadowsEnabled", shadowsEnabled);
    glActiveTexture(GL_TEXTURE0 + SHADOW_MAP_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, depthMapTexture);
    myBasicShader.setInt("shadowMap", SHADOW_MAP_TEXTURE_UNIT);

    int spotShadows = (shadowsEnabled && floodlightsOn) ? (int)glm::min(SPOT_LIGHTS.size(), (size_t)4) : 0;
    myBasicShader.setInt("numSpotShadows", spotShadows);
    myBasicShader.setMat4s("spotLightSpace", 4, &spotLightSpaceMatrices[0]);
    myBasicShader.setVec2("spotShadowNearFar", glm::vec2(SPOT_SHADOW_NEAR, SPOT_SHADOW_FAR));
    glActiveTexture(GL_TEXTURE0 + SPOT_SHADOW_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, spotShadowTexture);
    myBasicShader.setInt("spotShadowMaps", SPOT_SHADOW_TEXTURE_UNIT);
    glActiveTexture(GL_TEXTURE0);
}

void renderShadowPreview() {
    if (!showShadowMap || !shadowsEnabled) return;
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_DEPTH_TEST);
    shadowPreviewShader.useShaderProgram();
    shadowPreviewShader.setInt("shadowMap", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthMapTexture);
    glViewport(0, 0, SHADOW_PREVIEW_SIZE, SHADOW_PREVIEW_SIZE);
    glBindVertexArray(screenVAO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowPreviewFBO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}
