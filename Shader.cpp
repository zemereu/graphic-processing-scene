#include "Shader.hpp"

#include <set>

#include <glm/gtc/type_ptr.hpp>

namespace gps {
    static std::unordered_map<GLuint, std::unordered_map<std::string, GLint>>& locationCache() {
        static std::unordered_map<GLuint, std::unordered_map<std::string, GLint>> cache;
        return cache;
    }

    GLint Shader::location(GLuint program, const std::string& name) {
        std::unordered_map<std::string, GLint>& names = locationCache()[program];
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

    // compiles and links a program; 0 if something failed (the errors are printed)
    GLuint Shader::build(const std::string& vertexShaderFileName, const std::string& fragmentShaderFileName) {
        GLint compiled = 0, vertexOk = 0, linked = 0;
        std::string v = readShaderFile(vertexShaderFileName);
        const GLchar* vertexShaderString = v.c_str();
        GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertexShader, 1, &vertexShaderString, NULL);
        glCompileShader(vertexShader);
        shaderCompileLog(vertexShader);
        glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &vertexOk);

        std::string f = readShaderFile(fragmentShaderFileName);
        const GLchar* fragmentShaderString = f.c_str();
        GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragmentShader, 1, &fragmentShaderString, NULL);
        glCompileShader(fragmentShader);
        shaderCompileLog(fragmentShader);
        glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &compiled);

        GLuint program = glCreateProgram();
        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        // the tessellation stages, when this shader has them
        GLint tessOk = 1;
        GLuint tessShaders[2] = { 0, 0 };
        const std::string* tessFiles[2] = { &tessControlFile, &tessEvaluationFile };
        const GLenum tessTypes[2] = { GL_TESS_CONTROL_SHADER, GL_TESS_EVALUATION_SHADER };
        for (int k = 0; k < 2; k++) {
            if (tessFiles[k]->empty()) continue;
            std::string t = readShaderFile(*tessFiles[k]);
            const GLchar* tessString = t.c_str();
            tessShaders[k] = glCreateShader(tessTypes[k]);
            glShaderSource(tessShaders[k], 1, &tessString, NULL);
            glCompileShader(tessShaders[k]);
            shaderCompileLog(tessShaders[k]);
            GLint ok = 0;
            glGetShaderiv(tessShaders[k], GL_COMPILE_STATUS, &ok);
            tessOk = tessOk && ok;
            glAttachShader(program, tessShaders[k]);
        }
        glLinkProgram(program);
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        for (GLuint t : tessShaders) if (t) glDeleteShader(t);
        shaderLinkLog(program);
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!vertexOk || !compiled || !tessOk || !linked) {
            std::cout << "  in " << vertexShaderFileName << " / " << fragmentShaderFileName << std::endl;
            glDeleteProgram(program);
            return 0;
        }
        return program;
    }

    static std::vector<Shader*>& allShaders() {
        static std::vector<Shader*> shaders;
        return shaders;
    }

    void Shader::loadShader(std::string vertexShaderFileName, std::string fragmentShaderFileName) {
        vertexFile = vertexShaderFileName;
        fragmentFile = fragmentShaderFileName;
        this->shaderProgram = build(vertexFile, fragmentFile);
        if (std::find(allShaders().begin(), allShaders().end(), this) == allShaders().end()) allShaders().push_back(this);
    }

    void Shader::loadShader(std::string vertexShaderFileName, std::string tessControlFileName,
                            std::string tessEvaluationFileName, std::string fragmentShaderFileName) {
        tessControlFile = tessControlFileName;
        tessEvaluationFile = tessEvaluationFileName;
        loadShader(vertexShaderFileName, fragmentShaderFileName);
    }

    // the values of every uniform of one program, set again in another (by name): the new program
    // starts where the old one was, with the settings made once at the start too
    void Shader::copyUniforms(GLuint from, GLuint to) {
        GLint count = 0;
        glGetProgramiv(from, GL_ACTIVE_UNIFORMS, &count);
        glUseProgram(to);
        for (GLint u = 0; u < count; u++) {
            GLchar name[256];
            GLint size = 0;
            GLenum type = 0;
            glGetActiveUniform(from, (GLuint)u, sizeof(name), NULL, &size, &type, name);
            std::string base(name);
            if (base.size() > 3 && base.compare(base.size() - 3, 3, "[0]") == 0) base.resize(base.size() - 3);
            for (GLint e = 0; e < size; e++) {
                std::string element = size > 1 ? base + "[" + std::to_string(e) + "]" : std::string(name);
                GLint src = glGetUniformLocation(from, element.c_str());
                GLint dst = glGetUniformLocation(to, element.c_str());
                if (src < 0 || dst < 0) continue;
                GLfloat f[16];
                GLint i[4];
                switch (type) {
                case GL_FLOAT: glGetUniformfv(from, src, f); glUniform1fv(dst, 1, f); break;
                case GL_FLOAT_VEC2: glGetUniformfv(from, src, f); glUniform2fv(dst, 1, f); break;
                case GL_FLOAT_VEC3: glGetUniformfv(from, src, f); glUniform3fv(dst, 1, f); break;
                case GL_FLOAT_VEC4: glGetUniformfv(from, src, f); glUniform4fv(dst, 1, f); break;
                case GL_FLOAT_MAT3: glGetUniformfv(from, src, f); glUniformMatrix3fv(dst, 1, GL_FALSE, f); break;
                case GL_FLOAT_MAT4: glGetUniformfv(from, src, f); glUniformMatrix4fv(dst, 1, GL_FALSE, f); break;
                case GL_INT_VEC2: glGetUniformiv(from, src, i); glUniform2iv(dst, 1, i); break;
                default: glGetUniformiv(from, src, i); glUniform1iv(dst, 1, i); break;   // int, bool, samplers
                }
            }
        }
    }

    int Shader::reloadAll() {
        int failed = 0;
        GLint current = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &current);
        for (Shader* shader : allShaders()) {
            GLuint program = shader->build(shader->vertexFile, shader->fragmentFile);
            if (!program) {   // keeps the old program: the scene goes on as it was
                failed++;
                continue;
            }
            copyUniforms(shader->shaderProgram, program);
            if ((GLint)shader->shaderProgram == current) current = (GLint)program;
            glDeleteProgram(shader->shaderProgram);
            locationCache().erase(shader->shaderProgram);   // its id may be given to a later program
            shader->shaderProgram = program;
        }
        glUseProgram((GLuint)current);
        return failed;
    }

    void Shader::useShaderProgram() {
        glUseProgram(this->shaderProgram);
    }

}
