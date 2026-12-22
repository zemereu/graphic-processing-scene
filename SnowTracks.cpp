#include "SnowTracks.hpp"
#include "Traffic.hpp"
#include "Weather.hpp"
#include "Grass.hpp"

#include <glm/gtc/packing.hpp>
#include <vector>

bool snowTracksEnabled = true;
static GLuint trackTexture = 0;
static float snowfallClock = 0.0f;   // seconds of snowfall so far
static std::vector<glm::vec2> lastPedestrian, lastWheel;
const float STEP = 0.6f;   // meters between two stamps of the same foot or wheel

void initSnowTracks() {
    std::vector<unsigned short> zeros(SNOW_TRACK_SIZE * SNOW_TRACK_SIZE * 2, 0);
    glGenTextures(1, &trackTexture);
    glBindTexture(GL_TEXTURE_2D, trackTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, SNOW_TRACK_SIZE, SNOW_TRACK_SIZE, 0, GL_RG, GL_HALF_FLOAT, zeros.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// one texel: when (R, plus one so that 0 means never) and that it was stepped on (G: with the linear
// filter, G is how much of a spot was, and R / G its time)
static void stamp(const glm::vec2& xz) {
    glm::ivec2 t = glm::ivec2((xz / (2.0f * WORLD_HALF_SIZE) + 0.5f) * (float)SNOW_TRACK_SIZE);
    if (t.x < 0 || t.y < 0 || t.x >= SNOW_TRACK_SIZE || t.y >= SNOW_TRACK_SIZE) return;
    unsigned short texel[2] = { glm::packHalf1x16(snowfallClock + 1.0f), glm::packHalf1x16(1.0f) };
    glTexSubImage2D(GL_TEXTURE_2D, 0, t.x, t.y, 1, 1, GL_RG, GL_HALF_FLOAT, texel);
}

void updateSnowTracks() {
    if (snowEnabled) snowfallClock += precipitation * glm::min(deltaTime, 0.1f);
    if (!snowTracksEnabled || snowCover < 0.05f) return;
    glBindTexture(GL_TEXTURE_2D, trackTexture);
    lastPedestrian.resize(pedestrians.size(), glm::vec2(1e9f));
    for (size_t i = 0; i < pedestrians.size(); i++) {
        if (pedestrians[i].out) continue;
        glm::vec3 p = glm::vec3(pedestrianPose(pedestrians[i]).body[3]);
        glm::vec2 xz(p.x, p.z);
        if (glm::distance(xz, lastPedestrian[i]) < STEP) continue;
        lastPedestrian[i] = xz;
        stamp(xz);
    }
    // two wheels a car (the tracks of the front and back wheels fall on each other)
    lastWheel.resize(cars.size() * 2, glm::vec2(1e9f));
    for (size_t i = 0; i < cars.size(); i++) {
        if (cars[i].out) continue;
        glm::mat4 m = carMatrix(cars[i]);
        for (int side = 0; side < 2; side++) {
            glm::vec3 w = glm::vec3(m * glm::vec4(side ? 0.75f : -0.75f, 0.0f, 0.0f, 1.0f));
            glm::vec2 xz(w.x, w.z);
            glm::vec2& last = lastWheel[i * 2 + side];
            if (glm::distance(xz, last) < STEP) continue;
            // the whole way since the last stamp: a car can move more than a meter a frame
            int steps = glm::min((int)(glm::distance(xz, last) / STEP), 8);
            if (last.x > 1e8f) steps = 0;
            for (int k = 1; k <= steps; k++) stamp(glm::mix(last, xz, (float)k / (steps + 1)));
            stamp(xz);
            last = xz;
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void bindSnowTracks() {
    myBasicShader.useShaderProgram();
    glActiveTexture(GL_TEXTURE0 + SNOW_TRACK_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, trackTexture);
    glActiveTexture(GL_TEXTURE0);
    myBasicShader.setInt("snowTracks", SNOW_TRACK_TEXTURE_UNIT);
    myBasicShader.setInt("snowTracksOn", snowTracksEnabled);
    myBasicShader.setFloat("snowfallClock", snowfallClock);
    myBasicShader.setFloat("trackHalfSize", WORLD_HALF_SIZE);
}
