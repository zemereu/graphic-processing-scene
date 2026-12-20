#ifndef Model3D_hpp
#define Model3D_hpp

#include "Mesh.hpp"

#include "tiny_obj_loader.h"
#include "stb_image.h"

#include <iostream>
#include <string>
#include <vector>

namespace gps {

    struct BoundingBox {
        glm::vec3 min;
        glm::vec3 max;
    };

    class Model3D {

    public:
        ~Model3D();

		void LoadModel(std::string fileName);

		void LoadModel(std::string fileName, std::string basePath);

		void Draw(const gps::Shader& shaderProgram, GLsizei instances = 0);
		void SetInstanceBuffer(GLuint buffer, size_t first);
		void DrawMeshes(const gps::Shader& shaderProgram, const std::vector<bool>& visible);

		std::vector<BoundingBox> GetMeshBounds();
		// the textures of one mesh (the tessellated lake binds the water's own)
		const std::vector<Texture>& GetTextures(size_t mesh) const { return meshes[mesh].textures; }

		void BuildMerged(const std::vector<std::pair<const Model3D*, glm::mat4>>& copies, float tile);

    private:
        std::vector<gps::Mesh> meshes;
        std::vector<gps::Texture> loadedTextures;

		void ReadOBJ(std::string fileName, std::string basePath);

		gps::Texture LoadTexture(std::string path, std::string type);

		GLuint ReadTextureFromFile(const char* file_name);
    };
}

#endif
