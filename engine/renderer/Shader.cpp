#include "renderer/Shader.h"

#include "resources/AssetFiles.h"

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

bool expand(const AssetFiles& assets, const std::string& file, std::string& out, int depth, std::string& error) {
    std::string text;
    if (!assets.readText(file, text)) {
        error = "Shader-Datei fehlt: " + file;
        return false;
    }
    if (depth > 8) {
        error = "Shader #include zu tief verschachtelt: " + file;
        return false;
    }
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        const size_t inc = line.find("#include");
        if (inc != std::string::npos && line.find_first_not_of(" \t") == inc) {
            const size_t a = line.find('"', inc);
            const size_t b = a == std::string::npos ? a : line.find('"', a + 1);
            if (b == std::string::npos) {
                error = file + ": #include ohne Dateinamen in Anfuehrungszeichen";
                return false;
            }
            if (!expand(assets, "shaders/" + line.substr(a + 1, b - a - 1), out, depth + 1, error)) return false;
        } else {
            out += line;
            out += '\n';
        }
    }
    return true;
}

}  // namespace

std::unique_ptr<Shader> Shader::fromAssets(const AssetFiles& assets, const std::string& name, std::string& error) {
    std::string vs, fs;
    if (!expand(assets, "shaders/" + name + ".vert", vs, 0, error)) return nullptr;
    if (!expand(assets, "shaders/" + name + ".frag", fs, 0, error)) return nullptr;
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
