#include "renderer/Font.h"

#include "core/Log.h"

#include <stb_truetype.h>

namespace {
constexpr int kFirst = 32;
constexpr int kCount = 224;  // U+0020 .. U+00FF
}  // namespace

std::unique_ptr<Font> Font::load(const AssetFiles& assets, const std::string& file, float pixelSize) {
    std::vector<uint8_t> ttf;
    if (!assets.readBytes(file, ttf)) {
        LOG_WARN("Schrift nicht gefunden: %s", file.c_str());
        return nullptr;
    }
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
        LOG_WARN("Schrift defekt: %s", file.c_str());
        return nullptr;
    }

    std::unique_ptr<Font> f(new Font());
    f->size_ = pixelSize;
    std::vector<stbtt_bakedchar> baked(kCount);
    std::vector<uint8_t> alpha;
    int size = 256;
    for (; size <= 4096; size *= 2) {
        alpha.assign(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
        if (stbtt_BakeFontBitmap(ttf.data(), 0, pixelSize, alpha.data(), size, size, kFirst, kCount, baked.data()) > 0) break;
    }
    if (size > 4096) {
        LOG_WARN("Schrift %s: Groesse %.0f passt in keinen Atlas", file.c_str(), pixelSize);
        return nullptr;
    }
    f->atlasSize_ = size;

    std::vector<uint8_t> rgba(alpha.size() * 4);
    for (size_t i = 0; i < alpha.size(); ++i) {
        rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = alpha[i];
    }
    f->atlas_ = Texture::fromPixels(size, size, rgba.data(), false);

    for (const stbtt_bakedchar& b : baked)
        f->glyphs_.push_back({static_cast<float>(b.x0), static_cast<float>(b.y0), static_cast<float>(b.x1), static_cast<float>(b.y1), b.xoff, b.yoff, b.xadvance});

    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    const float scale = stbtt_ScaleForPixelHeight(&info, pixelSize);
    f->ascent_ = static_cast<float>(asc) * scale;
    f->lineHeight_ = static_cast<float>(asc - desc + gap) * scale;
    return f;
}

std::vector<unsigned> Font::decode(const std::string& s) {
    std::vector<unsigned> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c;
        int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        ++i;
        for (int k = 0; k < extra && i < s.size(); ++k, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
        out.push_back(cp);
    }
    return out;
}

const Font::Glyph& Font::glyph(unsigned cp) const {
    if (cp < static_cast<unsigned>(kFirst) || cp >= static_cast<unsigned>(kFirst + kCount)) cp = '?';
    return glyphs_[cp - kFirst];
}

float Font::width(const std::string& utf8) const {
    float w = 0.0f;
    for (unsigned cp : decode(utf8)) w += glyph(cp).advance;
    return w;
}
