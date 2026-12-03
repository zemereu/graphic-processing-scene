// SkyBox (Lab 10): a cube map (6 textures, one per face) drawn on a unit cube around the camera, behind everything.
// Load() reads the faces, Draw() draws the cube with a skybox shader; GetTextureId() gives the cube map to other
// shaders too (reflections: windows, water, wet ground).

#ifndef SkyBox_hpp
#define SkyBox_hpp

#include "Shader.hpp"

#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace gps {

    class SkyBox {

    public:
        // the faces in the order OpenGL numbers them: right (+X), left (-X), top (+Y), bottom (-Y), back (+Z),
        // front (-Z)
        void Load(const std::vector<std::string>& faces);
        // the cube around the camera: only the camera's rotation (the sky is infinitely far, it never gets closer);
        // drawn at the far plane after the objects, so only the pixels they left empty are filled. The shader is in
        // use and has its other uniforms (the textures, the fog) set.
        void Draw(gps::Shader& shader, const glm::mat4& viewMatrix, const glm::mat4& projectionMatrix);
        GLuint GetTextureId() const { return cubemapTexture; }

    private:
        GLuint skyboxVAO = 0, skyboxVBO = 0;
        GLuint cubemapTexture = 0;
        void InitSkyBox();
        GLuint LoadSkyBoxTextures(const std::vector<std::string>& faces);
    };

}

#endif /* SkyBox_hpp */
