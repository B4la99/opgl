#include "renderer/Texture.h"

#include <stb_image.h>

Texture::~Texture() {
    if (id_) glDeleteTextures(1, &id_);
}

namespace {
// Hochladen bindet die Textur. Damit das keine Bindung einer gerade benutzten Einheit (0..7) ueberschreibt,
// laeuft es auf einer eigenen Einheit; die vorher aktive wird danach wiederhergestellt.
struct UploadUnit {
    GLint previous = 0;
    UploadUnit() {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previous);
        glActiveTexture(GL_TEXTURE15);
    }
    ~UploadUnit() { glActiveTexture(static_cast<GLenum>(previous)); }
};
}  // namespace

std::unique_ptr<Texture> Texture::fromPixels(int width, int height, const uint8_t* rgba, bool srgb) {
    UploadUnit unit;
    std::unique_ptr<Texture> t(new Texture());
    t->width_ = width;
    t->height_ = height;
    glGenTextures(1, &t->id_);
    glBindTexture(GL_TEXTURE_2D, t->id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return t;
}

std::unique_ptr<Texture> Texture::fromImageBytes(const std::vector<uint8_t>& bytes, bool srgb) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &channels, 4);
    if (!pixels) return nullptr;
    auto t = fromPixels(w, h, pixels, srgb);
    stbi_image_free(pixels);
    return t;
}

std::unique_ptr<Texture> Texture::cubeFromImageBytes(const std::vector<std::vector<uint8_t>>& six, bool srgb) {
    if (six.size() != 6) return nullptr;
    UploadUnit unit;
    std::unique_ptr<Texture> t(new Texture());
    t->cube_ = true;
    glGenTextures(1, &t->id_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, t->id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int i = 0; i < 6; ++i) {
        int w = 0, h = 0, c = 0;
        stbi_uc* px = stbi_load_from_memory(six[static_cast<size_t>(i)].data(), static_cast<int>(six[static_cast<size_t>(i)].size()), &w, &h, &c, 4);
        if (!px || (i > 0 && (w != t->width_ || h != t->height_))) {
            if (px) stbi_image_free(px);
            return nullptr;
        }
        t->width_ = w;
        t->height_ = h;
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(i), 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, px);
        stbi_image_free(px);
    }
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    return t;
}

void Texture::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(cube_ ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, id_);
}
