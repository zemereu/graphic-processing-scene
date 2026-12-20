#include "Neon.hpp"
#include "Scene.hpp"
#include "Lighting.hpp"
#include "Renderer.hpp"

#include "stb_image.h"

#include <fstream>
#include <sstream>
#include <vector>

bool neonEnabled = true;
gps::Shader neonShader;

enum Flicker { STEADY, FLICKERS, LETTER_OUT };

// a sign in its building's own space: the middle of its bottom edge, which way it faces (degrees from +z
// towards +x), how wide it is
struct NeonSign {
    glm::mat4 (*building)();
    int text;
    glm::vec3 base;
    float facing;
    float width;
    glm::vec3 color;
    int flicker;
};

static glm::mat4 romanitaMatrix() { return placed(romanitaPlace); }

static const NeonSign SIGNS[] = {
    { satuMareMatrix, 0, { 0.0f, 92.0f, 10.8f }, 0.0f, 14.0f, { 1.0f, 0.12f, 0.08f }, STEADY },          // SATU MARE
    { satuMareMatrix, 4, { -25.0f, 18.2f, 58.5f }, 0.0f, 24.0f, { 1.0f, 0.15f, 0.1f }, LETTER_OUT },     // СЛАВА ТРУДУ
    { genexMatrix, 1, { -26.0f, 99.0f, 39.6f }, 0.0f, 18.0f, { 0.2f, 0.55f, 1.0f }, STEADY },           // ГЕНЕКС
    { panoramaMatrix, 2, { 0.0f, 41.7f, -7.0f }, 0.0f, 16.0f, { 1.0f, 0.3f, 0.6f }, STEADY },            // ОТЕЛЬ ПАНОРАМА
    { romanitaMatrix, 3, { 0.0f, 76.0f, 0.0f }, -60.0f, 19.0f, { 0.2f, 1.0f, 0.45f }, FLICKERS },        // ROMANIȚA
    { telefoaneMatrix, 5, { 13.6f, 27.6f, 0.0f }, 90.0f, 17.0f, { 1.0f, 0.75f, 0.25f }, STEADY },       // ТЕЛЕФОН
};
const int SIGN_COUNT = sizeof(SIGNS) / sizeof(SIGNS[0]);
const float ATLAS_WIDTH = 2048.0f, ROW_HEIGHT = 128.0f;

static GLuint neonVAO = 0, neonVBO = 0, neonTexture = 0;
static std::vector<float> textWidths;   // pixels
static int atlasRows = 1;

void initNeon() {
    neonShader.loadShader("shaders/neon.vert", "shaders/neon.frag");
    std::ifstream in("models/neon/neon.txt");
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line);
        float w;
        if (s >> w) textWidths.push_back(w);
    }
    atlasRows = glm::max((int)textWidths.size(), 1);
    int w, h, channels;
    unsigned char* pixels = stbi_load("models/neon/neon.png", &w, &h, &channels, 1);   // the tubes: one channel
    glGenTextures(1, &neonTexture);
    glBindTexture(GL_TEXTURE_2D, neonTexture);
    if (pixels) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glGenerateMipmap(GL_TEXTURE_2D);
        stbi_image_free(pixels);
    } else {
        textWidths.clear();   // no letters: no signs
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenVertexArrays(1, &neonVAO);
    glGenBuffers(1, &neonVBO);
    glBindVertexArray(neonVAO);
    glBindBuffer(GL_ARRAY_BUFFER, neonVBO);
    glBufferData(GL_ARRAY_BUFFER, SIGN_COUNT * 6 * 9 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)0);                     // position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(3 * sizeof(float)));   // uv in the atlas
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(5 * sizeof(float)));   // color, brightness
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
}

// how lit a sign is now: steady, flickering now and then, or with one letter that keeps going out
static float signBrightness(int flicker, float t, int index, float u) {
    if (flicker == FLICKERS) {
        float burst = glm::fract(t * 0.13f + index * 0.37f);
        if (burst > 0.82f) return (sin(t * 47.0f) * sin(t * 23.0f) > -0.1f) ? 1.0f : 0.08f;
        return 1.0f;
    }
    if (flicker == LETTER_OUT && u > 0.36f && u < 0.47f) {   // the "А" after "СЛАВ"
        float s = glm::fract(t * 0.21f);
        return s < 0.55f ? 0.05f : (sin(t * 31.0f) > 0.0f ? 1.0f : 0.1f);
    }
    return 1.0f;
}

void renderNeon() {
    if (!neonEnabled || textWidths.empty()) return;
    float night = 1.0f - glm::smoothstep(0.2f, 0.6f, dayFactor);
    float t = (float)glfwGetTime();
    std::vector<float> data;
    for (int i = 0; i < SIGN_COUNT; i++) {
        const NeonSign& sign = SIGNS[i];
        if (sign.text >= (int)textWidths.size()) continue;
        float aspect = textWidths[sign.text] / ROW_HEIGHT;
        float height = sign.width / aspect;
        float angle = glm::radians(sign.facing);
        glm::vec3 right(cos(angle), 0.0f, -sin(angle));   // along the sign, as read from in front of it
        glm::mat4 m = sign.building();
        glm::vec3 corners[4] = { sign.base - right * (0.5f * sign.width), sign.base + right * (0.5f * sign.width),
                                 sign.base + right * (0.5f * sign.width) + glm::vec3(0.0f, height, 0.0f),
                                 sign.base - right * (0.5f * sign.width) + glm::vec3(0.0f, height, 0.0f) };
        float u1 = textWidths[sign.text] / ATLAS_WIDTH;
        // the image is not flipped: its first row (the first text's top) is at v = 0
        float vTop = sign.text / (float)atlasRows, vBottom = (sign.text + 1) / (float)atlasRows;
        glm::vec2 uvs[4] = { { 0.0f, vBottom }, { u1, vBottom }, { u1, vTop }, { 0.0f, vTop } };
        // the letter that goes out gets its own brightness through the u coordinate (in the shader)
        const int order[6] = { 0, 1, 2, 0, 2, 3 };
        float lit = signBrightness(sign.flicker, t, i, 0.0f);
        for (int k : order) {
            glm::vec3 p = glm::vec3(m * glm::vec4(corners[k], 1.0f));
            data.insert(data.end(), { p.x, p.y, p.z, uvs[k].x, uvs[k].y, sign.color.r, sign.color.g, sign.color.b,
                                      sign.flicker == LETTER_OUT ? -lit : lit });
        }
    }
    neonShader.useShaderProgram();
    neonShader.setMat4("view", view);
    neonShader.setMat4("projection", projection);
    neonShader.setFloat("night", night);
    neonShader.setFloat("time", t);
    neonShader.setFloat("letterOut", signBrightness(LETTER_OUT, t, 0, 0.4f));
    neonShader.setFloat("letterU0", 0.36f * textWidths[4] / ATLAS_WIDTH);
    neonShader.setFloat("letterU1", 0.47f * textWidths[4] / ATLAS_WIDTH);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, neonTexture);
    neonShader.setInt("letters", 0);
    glBindVertexArray(neonVAO);
    glBindBuffer(GL_ARRAY_BUFFER, neonVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, data.size() * sizeof(float), data.data());
    glEnable(GL_BLEND);
    // by day: grey glass over the wall; at night: light added (the bloom makes the glow)
    if (night > 0.5f) glBlendFunc(GL_ONE, GL_ONE); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(data.size() / 9));
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}
