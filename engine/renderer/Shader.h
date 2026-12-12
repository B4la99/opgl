#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>

class AssetFiles;

// Kompiliertes und gelinktes GLSL-Programm (Vertex + Fragment).
// Wirft std::runtime_error mit dem GL-Log bei Compile-/Link-Fehlern.
class Shader {
public:
    Shader(const std::string& vertexSource, const std::string& fragmentSource);
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Laedt shaders/<name>.vert und shaders/<name>.frag aus den Packs. In den Dateien geht
    //   #include "datei.glsl"     (gesucht in shaders/, auch aus Packs)
    // nullptr + Meldung in `error` bei Fehlern.
    // instanced = true: Variante mit `#define INSTANCED 1` (Modellmatrix kommt als Vertex-Attribut 5..8). nullptr, wenn der
    // Vertex-Shader INSTANCED nicht kennt (dann einzeln zeichnen).
    static std::unique_ptr<Shader> fromAssets(const AssetFiles& assets, const std::string& name, std::string& error, bool instanced = false);

    void use() const;
    bool has(const std::string& name) const { return location(name) >= 0; }
    mutable unsigned frameStamp = 0;  // vom Renderer benutzt, um Pro-Frame-Uniforms nur einmal zu setzen

    void setInt(const std::string& name, int value) const;
    void setFloat(const std::string& name, float value) const;
    void setVec2(const std::string& name, const glm::vec2& value) const;
    void setVec3(const std::string& name, const glm::vec3& value) const;
    void setVec4(const std::string& name, const glm::vec4& value) const;
    void setMat3(const std::string& name, const glm::mat3& value) const;
    void setMat4(const std::string& name, const glm::mat4& value) const;
    void setMat4Array(const std::string& name, const glm::mat4* values, int count) const;

private:
    GLint location(const std::string& name) const;

    GLuint program_ = 0;
    mutable std::unordered_map<std::string, GLint> locations_;
};
