#ifndef Shader_hpp
#define Shader_hpp

#if defined (__APPLE__)
    #define GL_SILENCE_DEPRECATION
    #include <OpenGL/gl3.h>
#else
    #define GLEW_STATIC
    #include <GL/glew.h>
#endif

#include <fstream>
#include <sstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>

#include <glm/glm.hpp>

namespace gps {

    class Shader {

    public:
        GLuint shaderProgram;
        void loadShader(std::string vertexShaderFileName, std::string fragmentShaderFileName);
        // with tessellation: the control and evaluation stages between the vertex and the fragment shader
        void loadShader(std::string vertexShaderFileName, std::string tessControlFileName,
                        std::string tessEvaluationFileName, std::string fragmentShaderFileName);
        // every uniform's value from one program into another, by name (hot reload; the tessellated water
        // takes the main shader's state each frame)
        static void copyUniforms(GLuint from, GLuint to);
        void useShaderProgram();
        static GLint location(GLuint program, const std::string& name);
        // F5: compiles every shader again from its files; a program that fails keeps the old one.
        // Returns how many failed
        static int reloadAll();

        void setInt(const std::string& name, int value) const;
        void setFloat(const std::string& name, float value) const;
        void setVec2(const std::string& name, const glm::vec2& value) const;
        void setVec3(const std::string& name, const glm::vec3& value) const;
        void setVec4(const std::string& name, const glm::vec4& value) const;
        void setMat3(const std::string& name, const glm::mat3& value) const;
        void setMat4(const std::string& name, const glm::mat4& value) const;
        void setFloats(const std::string& name, int count, const float* values) const;
        void setVec3s(const std::string& name, int count, const glm::vec3* values) const;
        void setMat4s(const std::string& name, int count, const glm::mat4* values) const;

    private:
        std::string vertexFile, fragmentFile, tessControlFile, tessEvaluationFile;
        GLuint build(const std::string& vertexShaderFileName, const std::string& fragmentShaderFileName);
        std::string readShaderFile(std::string fileName);
        void shaderCompileLog(GLuint shaderId);
        void shaderLinkLog(GLuint shaderProgramId);
    };

}

#endif
