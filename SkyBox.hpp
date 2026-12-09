#ifndef SkyBox_hpp
#define SkyBox_hpp

#include "Shader.hpp"

#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace gps {

    class SkyBox {

    public:

        void Load(const std::vector<std::string>& faces);

        void Draw(gps::Shader& shader, const glm::mat4& viewMatrix, const glm::mat4& projectionMatrix);
        GLuint GetTextureId() const { return cubemapTexture; }

    private:
        GLuint skyboxVAO = 0, skyboxVBO = 0;
        GLuint cubemapTexture = 0;
        void InitSkyBox();
        GLuint LoadSkyBoxTextures(const std::vector<std::string>& faces);
    };

}

#endif
