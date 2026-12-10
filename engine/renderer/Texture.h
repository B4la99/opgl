#pragma once

#include <glad/gl.h>

#include <cstdint>
#include <memory>
#include <vector>

class Texture {
public:
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // srgb = true fuer Farbtexturen (Albedo, Emissive), false fuer Daten (Normal, Roughness, ...)
    static std::unique_ptr<Texture> fromImageBytes(const std::vector<uint8_t>& bytes, bool srgb = false);
    static std::unique_ptr<Texture> fromPixels(int width, int height, const uint8_t* rgba, bool srgb = false);
    // Sechs Bilder: +x, -x, +y, -y, +z, -z. nullptr, wenn eines fehlt/defekt ist oder die Groessen nicht passen.
    static std::unique_ptr<Texture> cubeFromImageBytes(const std::vector<std::vector<uint8_t>>& six, bool srgb = true);

    void bind(int unit = 0) const;
    bool isCube() const { return cube_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    Texture() = default;
    GLuint id_ = 0;
    int width_ = 0;
    int height_ = 0;
    bool cube_ = false;
};
