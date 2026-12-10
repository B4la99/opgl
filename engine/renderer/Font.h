#pragma once
// Schrift aus einer TTF-Datei (fonts/*.ttf in den Packs), in einen Atlas gebacken. Eine Schriftgroesse pro Font.
// Zeichen U+0020..U+00FF (Latin-1: auch ae oe ue ss e a). Text ist UTF-8.

#include "renderer/Texture.h"
#include "resources/AssetFiles.h"

#include <memory>
#include <string>
#include <vector>

class Font {
public:
    struct Glyph {
        float x0, y0, x1, y1;  // Pixel im Atlas
        float xoff, yoff;      // Versatz zur Grundlinie
        float advance;
    };

    // nullptr, wenn Datei fehlt/defekt
    static std::unique_ptr<Font> load(const AssetFiles& assets, const std::string& file, float pixelSize);

    float size() const { return size_; }
    float lineHeight() const { return lineHeight_; }
    float ascent() const { return ascent_; }
    float width(const std::string& utf8) const;
    const Texture& atlas() const { return *atlas_; }
    int atlasWidth() const { return atlasSize_; }

    // Zerlegt UTF-8; unbekannte Zeichen werden '?'
    static std::vector<unsigned> decode(const std::string& utf8);
    const Glyph& glyph(unsigned codepoint) const;

private:
    Font() = default;
    std::unique_ptr<Texture> atlas_;
    std::vector<Glyph> glyphs_;  // ab U+0020
    float size_ = 16.0f, lineHeight_ = 20.0f, ascent_ = 14.0f;
    int atlasSize_ = 512;
};
