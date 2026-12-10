#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Einfache Binaer-Serialisierung (little endian, wie auf allen Zielplattformen).
class ByteWriter {
public:
    std::vector<uint8_t> data;

    void u8(uint8_t v) { data.push_back(v); }
    void u16(uint16_t v) { raw(&v, sizeof v); }
    void u32(uint32_t v) { raw(&v, sizeof v); }
    void f32(float v) { raw(&v, sizeof v); }
    void boolean(bool v) { u8(v ? 1 : 0); }
    void vec3(const glm::vec3& v) {
        f32(v.x);
        f32(v.y);
        f32(v.z);
    }
    // Strings sind auf 255 Bytes begrenzt
    void str(const std::string& s) {
        const size_t n = s.size() > 255 ? 255 : s.size();
        u8(static_cast<uint8_t>(n));
        data.insert(data.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }

private:
    void raw(const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        data.insert(data.end(), b, b + n);
    }
};

// Liest sicher: bei zu wenig Daten wird ok() false und es kommen Nullen zurueck.
class ByteReader {
public:
    ByteReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    explicit ByteReader(const std::vector<uint8_t>& v) : p_(v.data()), n_(v.size()) {}

    bool ok() const { return ok_; }
    size_t remaining() const { return n_ - pos_; }

    uint8_t u8() {
        uint8_t v = 0;
        raw(&v, sizeof v);
        return v;
    }
    uint16_t u16() {
        uint16_t v = 0;
        raw(&v, sizeof v);
        return v;
    }
    uint32_t u32() {
        uint32_t v = 0;
        raw(&v, sizeof v);
        return v;
    }
    float f32() {
        float v = 0;
        raw(&v, sizeof v);
        return v;
    }
    bool boolean() { return u8() != 0; }
    glm::vec3 vec3() {
        const float x = f32();
        const float y = f32();
        const float z = f32();
        return glm::vec3(x, y, z);
    }
    std::string str() {
        const size_t n = u8();
        if (n > remaining()) {
            ok_ = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(p_ + pos_), n);
        pos_ += n;
        return s;
    }

private:
    void raw(void* out, size_t n) {
        if (!ok_ || n > remaining()) {
            ok_ = false;
            std::memset(out, 0, n);
            return;
        }
        std::memcpy(out, p_ + pos_, n);
        pos_ += n;
    }

    const uint8_t* p_;
    size_t n_;
    size_t pos_ = 0;
    bool ok_ = true;
};
