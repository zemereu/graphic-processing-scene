#include "SkyBox.hpp"
#include "stb_image.h"

#include <glm/gtc/type_ptr.hpp>
#include <iostream>

namespace gps {

    void SkyBox::Load(const std::vector<std::string>& faces) {
        cubemapTexture = LoadSkyBoxTextures(faces);
        InitSkyBox();
    }

    void SkyBox::Draw(gps::Shader& shader, const glm::mat4& viewMatrix, const glm::mat4& projectionMatrix) {
        shader.useShaderProgram();
        // only the rotation of the view: the translation is dropped, the cube moves with the camera
        glm::mat4 skyView = glm::mat4(glm::mat3(viewMatrix));
        shader.setMat4("view", skyView);
        shader.setMat4("projection", projectionMatrix);

        // the sky is written at depth 1 (the far plane): it passes only where the depth buffer is still clear
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);                     // seen from the inside
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);   // the wireframe/points view modes apply to the objects only
        glBindVertexArray(skyboxVAO);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
    }

    void SkyBox::InitSkyBox() {
        // the unit cube, 2 triangles per face
        const float v[] = {
            -1, 1,-1,  -1,-1,-1,   1,-1,-1,   1,-1,-1,   1, 1,-1,  -1, 1,-1,
            -1,-1, 1,  -1,-1,-1,  -1, 1,-1,  -1, 1,-1,  -1, 1, 1,  -1,-1, 1,
             1,-1,-1,   1,-1, 1,   1, 1, 1,   1, 1, 1,   1, 1,-1,   1,-1,-1,
            -1,-1, 1,  -1, 1, 1,   1, 1, 1,   1, 1, 1,   1,-1, 1,  -1,-1, 1,
            -1, 1,-1,   1, 1,-1,   1, 1, 1,   1, 1, 1,  -1, 1, 1,  -1, 1,-1,
            -1,-1,-1,  -1,-1, 1,   1,-1,-1,   1,-1,-1,  -1,-1, 1,   1,-1, 1,
        };
        glGenVertexArrays(1, &skyboxVAO);
        glGenBuffers(1, &skyboxVBO);
        glBindVertexArray(skyboxVAO);
        glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glBindVertexArray(0);
    }

    GLuint SkyBox::LoadSkyBoxTextures(const std::vector<std::string>& faces) {
        GLuint textureID;
        glGenTextures(1, &textureID);
        glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);
        // one face per target: GL_TEXTURE_CUBE_MAP_POSITIVE_X + i goes +X, -X, +Y, -Y, +Z, -Z
        for (GLuint i = 0; i < faces.size(); i++) {
            int width, height, channels;
            unsigned char* image = stbi_load(faces[i].c_str(), &width, &height, &channels, 4);
            if (!image) {
                std::cerr << "Skybox face failed to load: " << faces[i] << std::endl;
                continue;
            }
            // sRGB photo: the GPU converts it to linear colors when sampling, like the models' color textures
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_SRGB8, width, height, 0, GL_RGBA,
                GL_UNSIGNED_BYTE, image);
            stbi_image_free(image);
        }
        // mipmaps: the fog and the wet ground read a blurred level of the sky
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        return textureID;
    }

}
