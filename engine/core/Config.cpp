#include "core/Config.h"

#include <cctype>
#include <cstdlib>

namespace {

std::string trim(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

bool parseFloat(const std::string& s, float& out) {
    const std::string t = trim(s);
    if (t.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0') return false;
    out = static_cast<float>(v);
    return true;
}

}  // namespace

bool Config::Section::has(const std::string& key) const {
    for (const auto& e : entries)
        if (e.first == key) return true;
    return false;
}

std::string Config::Section::getString(const std::string& key, const std::string& def) const {
    for (const auto& e : entries)
        if (e.first == key) return e.second;
    return def;
}

float Config::Section::getFloat(const std::string& key, float def) const {
    float v = def;
    for (const auto& e : entries)
        if (e.first == key) return parseFloat(e.second, v) ? v : def;
    return def;
}

int Config::Section::getInt(const std::string& key, int def) const {
    return static_cast<int>(getFloat(key, static_cast<float>(def)));
}

bool Config::Section::getBool(const std::string& key, bool def) const {
    for (const auto& e : entries) {
        if (e.first != key) continue;
        std::string v;
        for (char c : e.second) v.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
        if (v == "false" || v == "no" || v == "off" || v == "0") return false;
        return def;
    }
    return def;
}

glm::vec3 Config::Section::getVec3(const std::string& key, const glm::vec3& def) const {
    for (const auto& e : entries) {
        if (e.first != key) continue;
        // "x, y, z" oder "x y z"
        std::string s = e.second;
        for (char& c : s)
            if (c == ',') c = ' ';
        glm::vec3 v = def;
        size_t pos = 0;
        for (int i = 0; i < 3; ++i) {
            while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
            size_t end = pos;
            while (end < s.size() && !std::isspace(static_cast<unsigned char>(s[end]))) ++end;
            float f = 0.0f;
            if (end == pos || !parseFloat(s.substr(pos, end - pos), f)) return def;
            v[i] = f;
            pos = end;
        }
        return v;
    }
    return def;
}

int Config::parse(const std::string& text) {
    int bad = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = trim(text.substr(pos, eol - pos));
        pos = eol + 1;

        if (line.empty() || line[0] == ';' || line[0] == '#') continue;

        if (line[0] == '[') {
            const size_t close = line.find(']');
            if (close == std::string::npos) {
                ++bad;
                continue;
            }
            sections_.push_back(Section{trim(line.substr(1, close - 1)), {}});
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string::npos || sections_.empty()) {
            ++bad;
            continue;
        }
        std::string value = line.substr(eq + 1);
        // Kommentar am Zeilenende
        const size_t comment = value.find(" ;");
        if (comment != std::string::npos) value = value.substr(0, comment);
        sections_.back().entries.emplace_back(trim(line.substr(0, eq)), trim(value));
    }
    return bad;
}

const Config::Section* Config::find(const std::string& name) const {
    for (const Section& s : sections_)
        if (s.name == name) return &s;
    return nullptr;
}

std::vector<const Config::Section*> Config::withPrefix(const std::string& prefix) const {
    std::vector<const Section*> out;
    for (const Section& s : sections_)
        if (s.name.compare(0, prefix.size(), prefix) == 0) out.push_back(&s);
    return out;
}

float Config::getFloat(const std::string& section, const std::string& key, float def) const {
    const Section* s = find(section);
    return s ? s->getFloat(key, def) : def;
}

int Config::getInt(const std::string& section, const std::string& key, int def) const {
    const Section* s = find(section);
    return s ? s->getInt(key, def) : def;
}

bool Config::getBool(const std::string& section, const std::string& key, bool def) const {
    const Section* s = find(section);
    return s ? s->getBool(key, def) : def;
}

std::string Config::getString(const std::string& section, const std::string& key, const std::string& def) const {
    const Section* s = find(section);
    return s ? s->getString(key, def) : def;
}

glm::vec3 Config::getVec3(const std::string& section, const std::string& key, const glm::vec3& def) const {
    const Section* s = find(section);
    return s ? s->getVec3(key, def) : def;
}
