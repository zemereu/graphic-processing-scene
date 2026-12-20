#ifndef Mesh_hpp
#define Mesh_hpp

#if defined (__APPLE__)
    #define GL_SILENCE_DEPRECATION
    #include <OpenGL/gl3.h>
#else
    #define GLEW_STATIC
    #include <GL/glew.h>
#endif

#include <glm/glm.hpp>

#include "Shader.hpp"

#include <string>
#include <vector>

namespace gps {

    struct Vertex {

        glm::vec3 Position;
        glm::vec3 Normal;
        glm::vec2 TexCoords;
    };

    struct Texture {

        GLuint id;
        std::string type;
        std::string path;
    };

    struct Material {

        glm::vec3 ambient;
        glm::vec3 diffuse;
        glm::vec3 specular;
    };

    struct Buffers {
        GLuint VAO;
        GLuint VBO;
        GLuint EBO;
    };

    class Mesh {

    public:
        std::vector<Vertex> vertices;
        std::vector<GLuint> indices;
        std::vector<Texture> textures;
        bool glass = false;
        bool grass = false;
        int ground = 0;
        bool paint = false;
        bool interior = false;   // a lit window: a room drawn behind it (interior mapping)
        bool parallax = false;
        bool foliage = false;
        bool evergreen = false;   // conifers (their needles stay in winter)     // leaves and needles: the sun shines through them from behind
        float roughness = 0.8f;   // physically based shading (Model3D.cpp gives them from the material)
        float metalness = 0.0f;   // has a height map: parallax occlusion mapping (the pavers, the cobblestones)

	    Mesh(std::vector<Vertex> vertices, std::vector<GLuint> indices, std::vector<Texture> textures);

	    Buffers getBuffers();

	    void Draw(const gps::Shader& shader, GLsizei instances = 0);

	    void setTreeBases(const std::vector<glm::vec4>& bases);

	    void setInstanceBuffer(GLuint buffer, size_t first);

	    static int drawCalls;   // in this frame, for the profiler

    private:

        Buffers buffers;

	    void setupMesh();

    };

}
#endif
