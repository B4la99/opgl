#include "renderer/Shader.h"

#include "resources/AssetFiles.h"
#include "resources/ShaderSource.h"

#include <glm/gtc/type_ptr.hpp>

#include <stdexcept>
#include <vector>

namespace {

GLuint compile(GLenum type, const std::string& source) {
    const GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> log(static_cast<size_t>(length > 1 ? length : 1));
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error(std::string(type == GL_VERTEX_SHADER ? "Vertex" : "Fragment") +
                                 "-Shader: " + log.data());
    }
    return shader;
}

}  // namespace

std::unique_ptr<Shader> Shader::fromAssets(const AssetFiles& assets, const std::string& name, std::string& error, bool instanced) {
    std::string vs, fs;
    if (!expandShaderSource(assets, "shaders/" + name + ".vert", vs, error)) return nullptr;
    if (instanced) {
        if (vs.find("INSTANCED") == std::string::npos) {
            error = "shaders/" + name + ": keine Instancing-Unterstuetzung";
            return nullptr;
        }
        const size_t eol = vs.find('\n');
        if (vs.compare(0, 8, "#version") != 0 || eol == std::string::npos) {
            error = "shaders/" + name + ": #version fehlt in der ersten Zeile";
            return nullptr;
        }
        vs.insert(eol + 1, "#define INSTANCED 1\n");
    }
    if (!expandShaderSource(assets, "shaders/" + name + ".frag", fs, error)) return nullptr;
    try {
        return std::make_unique<Shader>(vs, fs);
    } catch (const std::exception& e) {
        error = "shaders/" + name + ": " + e.what();
        return nullptr;
    }
}

Shader::Shader(const std::string& vertexSource, const std::string& fragmentSource) {
    const GLuint vs = compile(GL_VERTEX_SHADER, vertexSource);
    GLuint fs = 0;
    try {
        fs = compile(GL_FRAGMENT_SHADER, fragmentSource);
    } catch (...) {
        glDeleteShader(vs);
        throw;
    }

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> log(static_cast<size_t>(length > 1 ? length : 1));
        glGetProgramInfoLog(program_, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteProgram(program_);
        program_ = 0;
        throw std::runtime_error(std::string("Shader-Link: ") + log.data());
    }
}

Shader::~Shader() {
    if (program_) glDeleteProgram(program_);
}

void Shader::use() const {
    glUseProgram(program_);
}

GLint Shader::location(const std::string& name) const {
    auto it = locations_.find(name);
    if (it != locations_.end()) return it->second;
    const GLint loc = glGetUniformLocation(program_, name.c_str());
    locations_.emplace(name, loc);
    return loc;
}

void Shader::setInt(const std::string& name, int value) const {
    glUniform1i(location(name), value);
}
void Shader::setFloat(const std::string& name, float value) const {
    glUniform1f(location(name), value);
}
void Shader::setVec2(const std::string& name, const glm::vec2& value) const {
    glUniform2fv(location(name), 1, glm::value_ptr(value));
}
void Shader::setVec3(const std::string& name, const glm::vec3& value) const {
    glUniform3fv(location(name), 1, glm::value_ptr(value));
}
void Shader::setVec4(const std::string& name, const glm::vec4& value) const {
    glUniform4fv(location(name), 1, glm::value_ptr(value));
}
void Shader::setMat3(const std::string& name, const glm::mat3& value) const {
    glUniformMatrix3fv(location(name), 1, GL_FALSE, glm::value_ptr(value));
}
void Shader::setMat4(const std::string& name, const glm::mat4& value) const {
    glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value));
}
void Shader::setMat4Array(const std::string& name, const glm::mat4* values, int count) const {
    glUniformMatrix4fv(location(name), count, GL_FALSE, glm::value_ptr(values[0]));
}
