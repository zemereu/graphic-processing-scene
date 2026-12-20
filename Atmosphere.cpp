#include "Atmosphere.hpp"
#include "Lighting.hpp"
#include "Weather.hpp"
#include "PostProcess.hpp"

void drawFullscreen();   // PostProcess.cpp

#include <vector>

bool proceduralSkyEnabled = true;
GLuint atmosphereCubemap = 0;
static GLuint atmosphereFBO = 0;
static gps::Shader atmosphereShader;
static glm::vec3 lastSun(0.0f);
static float lastOvercast = -1.0f;
static bool lastProcedural = false;
static double lastUpdate = -1.0;
const double MIN_UPDATE_INTERVAL = 0.2;   // seconds: the sun moves slowly, the sky is drawn at most 5 times a second

// spherical harmonics of the sky (9 per color), already turned into irradiance / pi
static glm::vec3 daySH[9], nightSH[9];

static void shBasis(const glm::vec3& d, float* y) {
    y[0] = 0.282095f;
    y[1] = 0.488603f * d.y;
    y[2] = 0.488603f * d.z;
    y[3] = 0.488603f * d.x;
    y[4] = 1.092548f * d.x * d.y;
    y[5] = 1.092548f * d.y * d.z;
    y[6] = 0.315392f * (3.0f * d.z * d.z - 1.0f);
    y[7] = 1.092548f * d.x * d.z;
    y[8] = 0.546274f * (d.x * d.x - d.y * d.y);
}

static glm::vec3 faceDirection(int face, float u, float v) {
    switch (face) {
    case 0: return glm::vec3(1.0f, -v, -u);
    case 1: return glm::vec3(-1.0f, -v, u);
    case 2: return glm::vec3(u, 1.0f, v);
    case 3: return glm::vec3(u, -1.0f, -v);
    case 4: return glm::vec3(u, -v, 1.0f);
    default: return glm::vec3(-u, -v, -1.0f);
    }
}

// the cubemap read back at a small mip level (16 x 16 a face) and projected onto the harmonics; the cosine
// lobe of the irradiance is folded in (Ramamoorthi and Hanrahan), and the division by pi of a Lambert surface
static void projectSH(GLuint cubemap, bool srgb, float scale, glm::vec3* sh) {
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemap);
    int level = 0, size = 0;
    for (;; level++) {
        glGetTexLevelParameteriv(GL_TEXTURE_CUBE_MAP_POSITIVE_X, level, GL_TEXTURE_WIDTH, &size);
        if (size <= 16) break;
    }
    if (size <= 0) size = 1;
    std::vector<float> pixels(size * size * 3);
    for (int i = 0; i < 9; i++) sh[i] = glm::vec3(0.0f);
    for (int face = 0; face < 6; face++) {
        glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, level, GL_RGB, GL_FLOAT, pixels.data());
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                float u = (x + 0.5f) / size * 2.0f - 1.0f, v = (y + 0.5f) / size * 2.0f - 1.0f;
                float solidAngle = 4.0f / (size * size) / pow(1.0f + u * u + v * v, 1.5f);
                glm::vec3 d = glm::normalize(faceDirection(face, u, v));
                const float* p = &pixels[(y * size + x) * 3];
                glm::vec3 c(p[0], p[1], p[2]);
                if (srgb) c = glm::pow(c, glm::vec3(2.2f));
                c *= scale * solidAngle;
                float basis[9];
                shBasis(d, basis);
                for (int i = 0; i < 9; i++) sh[i] += c * basis[i];
            }
        }
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    const float band[9] = { 1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
    for (int i = 0; i < 9; i++) sh[i] *= band[i];   // A_l / pi
}

void initAtmosphere() {
    atmosphereShader.loadShader("shaders/screen.vert", "shaders/atmosphere.frag");
    glGenTextures(1, &atmosphereCubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, atmosphereCubemap);
    for (int i = 0; i < 6; i++) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA16F, ATMOSPHERE_SIZE, ATMOSPHERE_SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glGenFramebuffers(1, &atmosphereFBO);
    // the night sky does not change: its harmonics once (the photo, as dim as the shaders show it)
    projectSH(nightSky.GetTextureId(), true, NIGHT_SKY_BRIGHTNESS, nightSH);
    updateAtmosphere(true);
}

void updateAtmosphere(bool force) {
    glm::vec3 sun = sunDirection(timeOfDay);
    bool changed = force || proceduralSkyEnabled != lastProcedural || glm::distance(sun, lastSun) > 0.003f ||
                   fabs(overcast - lastOvercast) > 0.02f;
    double now = glfwGetTime();
    if (!changed || (!force && proceduralSkyEnabled == lastProcedural && now - lastUpdate < MIN_UPDATE_INTERVAL)) return;
    lastUpdate = now;
    lastSun = sun;
    lastOvercast = overcast;
    lastProcedural = proceduralSkyEnabled;
    if (proceduralSkyEnabled) {
        GLint previousFBO, viewport[4];
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glBindFramebuffer(GL_FRAMEBUFFER, atmosphereFBO);
        glViewport(0, 0, ATMOSPHERE_SIZE, ATMOSPHERE_SIZE);
        glDisable(GL_DEPTH_TEST);
        atmosphereShader.useShaderProgram();
        atmosphereShader.setVec3("realSunDir", sun);
        atmosphereShader.setFloat("overcast", overcast);
        atmosphereShader.setFloat("intensity", ATMOSPHERE_INTENSITY);
        for (int face = 0; face < 6; face++) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, atmosphereCubemap, 0);
            atmosphereShader.setInt("face", face);
            drawFullscreen();
        }
        glEnable(GL_DEPTH_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, previousFBO);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, atmosphereCubemap);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        projectSH(atmosphereCubemap, false, 1.0f, daySH);
    } else {
        projectSH(daySky.GetTextureId(), true, 1.0f, daySH);
    }
}

void setSkyLightUniforms(gps::Shader& shader) {
    glm::vec3 sh[9];
    // the computed sky is as dark as the hour already; the photo is faded by the daylight
    for (int i = 0; i < 9; i++) sh[i] = nightSH[i] * (1.0f - dayFactor) + daySH[i] * (proceduralSkyEnabled ? 1.0f : dayFactor);
    shader.setVec3s("skySH", 9, sh);
}
