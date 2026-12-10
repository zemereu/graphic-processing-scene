#include "Shader.hpp"

#include <set>

#include <glm/gtc/type_ptr.hpp>

namespace gps {
    GLint Shader::location(GLuint program, const std::string& name) {
        static std::unordered_map<GLuint, std::unordered_map<std::string, GLint>> cache;
        std::unordered_map<std::string, GLint>& names = cache[program];
        auto found = names.find(name);
        if (found != names.end()) return found->second;
        GLint loc = glGetUniformLocation(program, name.c_str());
        names[name] = loc;
        return loc;
    }

    void Shader::setInt(const std::string& name, int value) const {
        glUniform1i(location(shaderProgram, name), value);
    }

    void Shader::setFloat(const std::string& name, float value) const {
        glUniform1f(location(shaderProgram, name), value);
    }

    void Shader::setVec2(const std::string& name, const glm::vec2& value) const {
        glUniform2fv(location(shaderProgram, name), 1, glm::value_ptr(value));
    }

    void Shader::setVec3(const std::string& name, const glm::vec3& value) const {
        glUniform3fv(location(shaderProgram, name), 1, glm::value_ptr(value));
    }

    void Shader::setVec4(const std::string& name, const glm::vec4& value) const {
        glUniform4fv(location(shaderProgram, name), 1, glm::value_ptr(value));
    }

    void Shader::setMat3(const std::string& name, const glm::mat3& value) const {
        glUniformMatrix3fv(location(shaderProgram, name), 1, GL_FALSE, glm::value_ptr(value));
    }

    void Shader::setMat4(const std::string& name, const glm::mat4& value) const {
        glUniformMatrix4fv(location(shaderProgram, name), 1, GL_FALSE, glm::value_ptr(value));
    }

    void Shader::setFloats(const std::string& name, int count, const float* values) const {
        glUniform1fv(location(shaderProgram, name), count, values);
    }

    void Shader::setVec3s(const std::string& name, int count, const glm::vec3* values) const {
        glUniform3fv(location(shaderProgram, name), count, glm::value_ptr(values[0]));
    }

    void Shader::setMat4s(const std::string& name, int count, const glm::mat4* values) const {
        glUniformMatrix4fv(location(shaderProgram, name), count, GL_FALSE, glm::value_ptr(values[0]));
    }

    static std::string folderOf(const std::string& path) {
        size_t slash = path.find_last_of("/\\");
        return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
    }

    // GLSL has no #include: each #include "file" is replaced by that file (once per shader)
    static std::string expandIncludes(const std::string& fileName, std::set<std::string>& included, int depth) {
        std::ifstream shaderFile(fileName);
        if (!shaderFile) {
            std::cout << "Could not open the shader file " << fileName << std::endl;
            return std::string();
        }
        std::stringstream result;
        std::string line;
        while (std::getline(shaderFile, line)) {
            size_t start = line.find_first_not_of(" \t");
            if (start != std::string::npos && line.compare(start, 8, "#include") == 0) {
                size_t open = line.find('"', start);
                size_t close = open == std::string::npos ? open : line.find('"', open + 1);
                if (close == std::string::npos || depth > 8) {
                    std::cout << "Bad #include in " << fileName << ": " << line << std::endl;
                    continue;
                }
                std::string path = folderOf(fileName) + line.substr(open + 1, close - open - 1);
                if (included.insert(path).second) {
                    result << expandIncludes(path, included, depth + 1);
                }
                continue;
            }
            result << line << '\n';
        }
        return result.str();
    }

    std::string Shader::readShaderFile(std::string fileName) {
        std::set<std::string> included;
        return expandIncludes(fileName, included, 0);
    }

    void Shader::shaderCompileLog(GLuint shaderId) {
        GLint success;
        GLchar infoLog[512];

        glGetShaderiv(shaderId, GL_COMPILE_STATUS, &success);

        if(!success) {

            glGetShaderInfoLog(shaderId, 512, NULL, infoLog);
            std::cout << "Shader compilation error\n" << infoLog << std::endl;
        }
    }

    void Shader::shaderLinkLog(GLuint shaderProgramId) {
        GLint success;
        GLchar infoLog[512];

        glGetProgramiv(shaderProgramId, GL_LINK_STATUS, &success);
        if(!success) {
            glGetProgramInfoLog(shaderProgram, 512, NULL, infoLog);
            std::cout << "Shader linking error\n" << infoLog << std::endl;
        }
    }

    void Shader::loadShader(std::string vertexShaderFileName, std::string fragmentShaderFileName) {
        std::string v = readShaderFile(vertexShaderFileName);
        const GLchar* vertexShaderString = v.c_str();
        GLuint vertexShader;
        vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertexShader, 1, &vertexShaderString, NULL);
        glCompileShader(vertexShader);
        shaderCompileLog(vertexShader);

        std::string f = readShaderFile(fragmentShaderFileName);
        const GLchar* fragmentShaderString = f.c_str();
        GLuint fragmentShader;
        fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragmentShader, 1, &fragmentShaderString, NULL);
        glCompileShader(fragmentShader);
        shaderCompileLog(fragmentShader);

        this->shaderProgram = glCreateProgram();
        glAttachShader(this->shaderProgram, vertexShader);
        glAttachShader(this->shaderProgram, fragmentShader);
        glLinkProgram(this->shaderProgram);
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        shaderLinkLog(this->shaderProgram);
    }

    void Shader::useShaderProgram() {
        glUseProgram(this->shaderProgram);
    }

}
