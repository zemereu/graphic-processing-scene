#include "PostProcess.hpp"
#include "Renderer.hpp"
#include "Lighting.hpp"
#include "Tour.hpp"

#include <cmath>

bool bloomEnabled = true;
gps::Shader bloomShader;
float gloomFilter = 0.0f;
GLuint bloomFBO[2] = { 0, 0 }, bloomTexture[2] = { 0, 0 };

void initPostProcess() {
    bloomShader.loadShader("shaders/screen.vert", "shaders/bloom.frag");
}

void createPostProcessBuffers(int width, int height) {
    int w = glm::max(width / 2, 1), h = glm::max(height / 2, 1);
    for (int i = 0; i < 2; i++) createTarget(bloomFBO[i], bloomTexture[i], w, h, GL_RGBA16F);
}

void deletePostProcessBuffers() {
    for (int i = 0; i < 2; i++) deleteTarget(bloomFBO[i], bloomTexture[i]);
}

void drawFullscreen() {
    glBindVertexArray(screenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void bindTexture(int unit, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
}

void renderBloom() {
    bloomShader.useShaderProgram();
    bloomShader.setInt("image", 0);
    bloomShader.setFloat("threshold", BLOOM_THRESHOLD);

    glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[0]);
    bloomShader.setInt("mode", 0);
    bindTexture(0, resolveTexture);
    drawFullscreen();

    bloomShader.setInt("mode", 1);
    glm::vec2 texel(1.0f / glm::max(sceneWidth / 2, 1), 1.0f / glm::max(sceneHeight / 2, 1));
    for (int i = 0; i < BLOOM_BLUR_PASSES; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[1]);
        bloomShader.setVec2("direction", glm::vec2(texel.x, 0.0f));
        bindTexture(0, bloomTexture[0]);
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO[0]);
        bloomShader.setVec2("direction", glm::vec2(0.0f, texel.y));
        bindTexture(0, bloomTexture[1]);
        drawFullscreen();
    }
}

bool postProcessActive() {
    return viewMode == VIEW_SOLID;
}

void renderPostProcess() {
    if (!postProcessActive() || !bloomEnabled) return;
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB); 
    glViewport(0, 0, glm::max(sceneWidth / 2, 1), glm::max(sceneHeight / 2, 1));

    renderBloom();

    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}

void renderScreenQuad() {
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); 
    glDisable(GL_DEPTH_TEST);
    screenShader.useShaderProgram();
    screenShader.setInt("screenTexture", 0);
    screenShader.setInt("bloomTexture", 1);
    bindTexture(0, resolveTexture);
    bindTexture(1, bloomTexture[0]);
    glActiveTexture(GL_TEXTURE0);
    screenShader.setFloat("bloomStrength", (postProcessActive() && bloomEnabled) ? BLOOM_STRENGTH : 0.0f);
    screenShader.setFloat("exposure", glm::mix(EXPOSURE_NIGHT, EXPOSURE_DAY, dayFactor));
    screenShader.setFloat("fade", screenFade);
    screenShader.setFloat("gloom", gloomFilter);
    screenShader.setFloat("grainSeed", (float)fmod(glfwGetTime() * 7.13, 100.0));
    drawFullscreen();
    glEnable(GL_DEPTH_TEST);
    applyViewMode();
}
