#include "resources/SceneData.h"

#include "resources/AssetFiles.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr int kMaxDepth = 8;
constexpr int kMaxCopies = 20000;  // Summe aller Kopien eines repeat (Schutz vor Tippfehlern)

struct Ov {
    std::string path, key, value;
};

bool truthy(const std::string& v) { return v == "true" || v == "1" || v == "yes" || v == "ja" || v == "on"; }

std::vector<float> floats(const std::string& text) {
    std::string s = text;
    for (char& c : s)
        if (c == ',') c = ' ';
    std::vector<float> out;
    const char* p = s.c_str();
    while (*p) {
        char* end = nullptr;
        const float f = std::strtof(p, &end);
        if (end == p) {
            if (*p == ' ' || *p == '\t') {
                ++p;
                continue;
            }
            break;
        }
        out.push_back(f);
        p = end;
    }
    return out;
}

// "2" -> (2,2,2), "1, 2, 3" -> (1,2,3)
glm::vec3 vecOrScalar(const Config::Section& s, const char* key, const glm::vec3& def) {
    if (!s.has(key)) return def;
    const std::vector<float> f = floats(s.getString(key));
    if (f.size() == 1) return glm::vec3(f[0]);
    if (f.size() >= 3) return glm::vec3(f[0], f[1], f[2]);
    return def;
}

std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t c = s.find(',', pos);
        if (c == std::string::npos) c = s.size();
        std::string part = s.substr(pos, c - pos);
        const size_t a = part.find_first_not_of(" \t"), b = part.find_last_not_of(" \t");
        if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
        pos = c + 1;
    }
    return out;
}

glm::mat4 trs(const glm::vec3& pos, float yawDeg, float pitchDeg, float rollDeg, const glm::vec3& scale) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
    m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0, 1, 0));
    m = glm::rotate(m, glm::radians(pitchDeg), glm::vec3(1, 0, 0));
    m = glm::rotate(m, glm::radians(rollDeg), glm::vec3(0, 0, 1));
    return glm::scale(m, scale);
}

void setKey(Config::Section& s, const std::string& key, const std::string& value) {
    for (auto& e : s.entries)
        if (e.first == key) {
            e.second = value;
            return;
        }
    s.entries.emplace_back(key, value);
}

// SplitMix64: klein, schnell, auf jeder Plattform gleich -> reproduzierbare Streuung
struct Rng {
    uint64_t s;
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float unit() { return static_cast<float>(next() >> 40) / 16777216.0f; }   // [0,1)
    float signedUnit() { return unit() * 2.0f - 1.0f; }                       // [-1,1)
};

uint64_t hashStr(const std::string& s, uint64_t h) {
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}

struct Resolver {
    const SceneReader& reader;
    SceneData& out;
    std::string error;

    bool fail(const std::string& e) {
        if (error.empty()) error = e;
        return false;
    }

    glm::mat4 localOf(const Config::Section& s, const std::string& type) const {
        if (s.has("matrix")) {
            const std::vector<float> f = floats(s.getString("matrix"));
            if (f.size() == 16) {
                glm::mat4 m(1.0f);
                for (int i = 0; i < 16; ++i) m[i / 4][i % 4] = f[i];
                return m;
            }
        }
        glm::vec3 scale(1.0f);
        if (type == "box" || type == "shape") scale = vecOrScalar(s, "size", glm::vec3(1.0f));
        else if (type == "sphere") scale = s.has("diameter") ? glm::vec3(s.getFloat("diameter", 1.0f)) : vecOrScalar(s, "size", glm::vec3(1.0f));
        else if (type == "model") scale = vecOrScalar(s, "scale", glm::vec3(1.0f));
        return trs(s.getVec3("pos"), s.getFloat("yaw"), s.getFloat("pitch"), s.getFloat("roll"), scale);
    }

    bool run(const std::string& sceneName, const glm::mat4& parent, const std::vector<Ov>& inherited, int depth,
             std::vector<std::string>& stack, const std::string& prefix, uint64_t salt) {
        if (depth > kMaxDepth) return fail("Szene '" + sceneName + "' zu tief verschachtelt (max. " + std::to_string(kMaxDepth) + ")");
        if (std::find(stack.begin(), stack.end(), sceneName) != stack.end()) {
            std::string chain;
            for (const std::string& s : stack) chain += s + " -> ";
            return fail("Zyklus in Szenen: " + chain + sceneName);
        }
        Config cfg;
        if (!reader(sceneName, cfg)) {
            if (depth == 0) return fail("Szene nicht gefunden: " + sceneName);
            out.warnings.push_back("Szene nicht gefunden: " + sceneName + " (in " + prefix + ")");
            return true;
        }
        stack.push_back(sceneName);
        std::vector<Config::Section> secs = cfg.sections();
        std::vector<std::vector<Ov>> pending(secs.size());
        std::vector<bool> removed(secs.size(), false);

        // 1) Overrides von aussen auf die Elemente dieser Szene
        for (const Ov& o : inherited) {
            const size_t slash = o.path.find('/');
            const std::string head = o.path.substr(0, slash);
            const std::string rest = slash == std::string::npos ? std::string() : o.path.substr(slash + 1);
            bool hit = false;
            for (size_t i = 0; i < secs.size(); ++i) {
                if (sceneElementName(secs[i].name) != head) continue;
                hit = true;
                if (!rest.empty()) {
                    if (!sceneIsType(secs[i].name, "instance"))
                        out.warnings.push_back("Override '" + o.path + "." + o.key + "': '" + head + "' ist keine Instanz (" + sceneName + ")");
                    else pending[i].push_back(Ov{rest, o.key, o.value});
                } else if (o.key == "remove") {
                    removed[i] = truthy(o.value);
                } else {
                    setKey(secs[i], o.key, o.value);
                }
            }
            if (!hit) out.warnings.push_back("Override ohne Ziel: " + o.path + "." + o.key + " (Szene " + sceneName + ")");
        }

        // 2) Elemente der Reihe nach
        for (size_t i = 0; i < secs.size(); ++i) {
            Config::Section& s = secs[i];
            if (removed[i] || truthy(s.getString("remove"))) continue;
            const std::string elem = sceneElementName(s.name);
            const std::string path = prefix.empty() ? elem : prefix + "/" + elem;

            if (sceneIsType(s.name, "scene")) continue;  // Meta
            if (sceneIsType(s.name, "env") || sceneIsType(s.name, "post") || sceneIsType(s.name, "camera")) {
                if (depth == 0) out.globals.push_back(s);
                continue;
            }
            if (sceneIsType(s.name, "instance")) {
                if (!instance(s, pending[i], parent, depth, stack, path, salt)) return false;
                continue;
            }
            static const char* kTypes[] = {"box", "sphere", "shape", "model", "light", "particles", "sound"};
            const char* type = nullptr;
            for (const char* t : kTypes)
                if (sceneIsType(s.name, t)) type = t;
            if (!type) {
                out.warnings.push_back("Unbekannter Abschnitt [" + s.name + "] in Szene " + sceneName);
                continue;
            }
            SceneNode n;
            n.type = type;
            n.path = path;
            n.params = s;
            n.world = parent * localOf(s, n.type);
            out.nodes.push_back(std::move(n));
        }
        stack.pop_back();
        return true;
    }

    bool instance(const Config::Section& s, const std::vector<Ov>& outer, const glm::mat4& parent, int depth,
                  std::vector<std::string>& stack, const std::string& path, uint64_t salt) {
        const std::vector<std::string> scenes = splitList(s.getString("scene"));
        if (scenes.empty()) {
            out.warnings.push_back("[" + s.name + "] ohne scene = ...");
            return true;
        }
        // eigene Overrides (Schluessel mit Punkt), danach die von aussen: aeussere gewinnen
        std::vector<Ov> ovs;
        for (const auto& e : s.entries) {
            const size_t dot = e.first.rfind('.');
            if (dot == std::string::npos || dot == 0 || dot + 1 >= e.first.size()) continue;
            ovs.push_back(Ov{e.first.substr(0, dot), e.first.substr(dot + 1), e.second});
        }
        ovs.insert(ovs.end(), outer.begin(), outer.end());

        const std::vector<float> rep = floats(s.getString("repeat", "1"));
        const std::vector<float> sp = floats(s.getString("spacing", "1"));
        auto cnt = [&](size_t i) { return rep.size() > i ? std::max(1, static_cast<int>(rep[i])) : 1; };
        const int nx = rep.size() == 1 ? std::max(1, static_cast<int>(rep[0])) : cnt(0), ny = rep.size() == 1 ? 1 : cnt(1),
                  nz = rep.size() == 1 ? 1 : cnt(2);
        if (static_cast<long long>(nx) * ny * nz > kMaxCopies) return fail("[" + s.name + "]: repeat zu gross (max. " + std::to_string(kMaxCopies) + ")");
        glm::vec3 spacing(1.0f);
        if (sp.size() == 1) spacing = glm::vec3(sp[0]);
        else if (sp.size() >= 3) spacing = glm::vec3(sp[0], sp[1], sp[2]);

        const glm::vec3 pos = s.getVec3("pos");
        const glm::vec3 scale = vecOrScalar(s, "scale", glm::vec3(1.0f));
        const glm::vec3 jitter = s.getVec3("jitter");
        const float jitterYaw = s.getFloat("jitter_yaw");
        const uint64_t seed = hashStr(path, static_cast<uint64_t>(s.getInt("seed", 0)) * 0x9E3779B97F4A7C15ull + salt);

        int idx = 0;
        for (int k = 0; k < nz; ++k)
            for (int j = 0; j < ny; ++j)
                for (int i = 0; i < nx; ++i, ++idx) {
                    Rng rng{seed + static_cast<uint64_t>(idx) * 0xD1B54A32D192ED03ull};
                    const std::string& pick = scenes.size() == 1 ? scenes[0] : scenes[rng.next() % scenes.size()];
                    glm::vec3 p = pos + glm::vec3(i, j, k) * spacing;
                    p += glm::vec3(rng.signedUnit(), rng.signedUnit(), rng.signedUnit()) * jitter;
                    const float yaw = s.getFloat("yaw") + rng.signedUnit() * jitterYaw;
                    const glm::mat4 local = trs(p, yaw, s.getFloat("pitch"), s.getFloat("roll"), scale);
                    const std::string childPath = nx * ny * nz > 1 ? path + "#" + std::to_string(idx) : path;
                    if (!run(pick, parent * local, ovs, depth + 1, stack, childPath, seed + static_cast<uint64_t>(idx))) return false;
                }
        return true;
    }
};

std::string fmt(float v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.9g", static_cast<double>(v));
    return b;
}
std::string fmtVec(const glm::vec3& v) { return fmt(v.x) + ", " + fmt(v.y) + ", " + fmt(v.z); }
}  // namespace

bool sceneIsType(const std::string& name, const char* type) {
    const size_t n = std::char_traits<char>::length(type);
    return name.compare(0, n, type) == 0 && (name.size() == n || name[n] == ' ');
}

std::string sceneElementName(const std::string& name) {
    const size_t sp = name.find(' ');
    if (sp == std::string::npos) return std::string();
    const size_t a = name.find_first_not_of(' ', sp);
    return a == std::string::npos ? std::string() : name.substr(a);
}

const Config::Section* SceneData::global(const char* type) const {
    for (const Config::Section& s : globals)
        if (sceneIsType(s.name, type)) return &s;
    return nullptr;
}

bool resolveScene(const SceneReader& reader, const std::string& name, SceneData& out, std::string& error) {
    out = SceneData{};
    Resolver r{reader, out, {}};
    std::vector<std::string> stack;
    const bool ok = r.run(name, glm::mat4(1.0f), {}, 0, stack, "", 0);
    error = r.error;
    return ok;
}

bool mergeSceneLayers(const std::vector<std::string>& layers, Config& out) {
    out = Config();
    bool any = false;
    for (const std::string& text : layers) {
        Config c;
        c.parse(text);
        bool patch = false;
        std::vector<Config::Section> body;
        for (Config::Section& s : c.sections()) {
            if (s.name == "scene") {
                patch = s.getString("mode") == "patch";
                continue;
            }
            body.push_back(std::move(s));
        }
        std::vector<Config::Section>& dst = out.sections();
        if (!patch || !any) {
            dst = std::move(body);
            any = true;
            continue;
        }
        for (Config::Section& s : body) {
            auto it = std::find_if(dst.begin(), dst.end(), [&](const Config::Section& d) { return d.name == s.name; });
            if (truthy(s.getString("remove"))) {
                if (it != dst.end()) dst.erase(it);
            } else if (it == dst.end()) {
                dst.push_back(std::move(s));
            } else {
                for (const auto& e : s.entries) setKey(*it, e.first, e.second);
            }
        }
    }
    return any;
}

SceneReader sceneReaderFor(const AssetFiles& assets) {
    return [&assets](const std::string& name, Config& out) {
        return mergeSceneLayers(assets.readTextLayers("scenes/" + name + ".scene"), out);
    };
}

std::string sceneToText(const SceneData& data) {
    std::string t = "; gebackene Szene (flach) - erzeugt aus Prefabs\n";
    auto section = [&](const std::string& name) { t += "\n[" + name + "]\n"; };
    for (const Config::Section& g : data.globals) {
        section(g.name);
        for (const auto& e : g.entries) t += e.first + " = " + e.second + "\n";
    }
    static const char* kTransformKeys[] = {"pos", "yaw", "pitch", "roll", "size", "diameter", "scale", "matrix", "remove"};
    for (const SceneNode& n : data.nodes) {
        std::string name = n.path;
        for (char& c : name)
            if (c == ']' || c == '[' || c == ' ') c = '_';
        section(n.type + " " + name);
        const bool hasMatrix = n.type == "box" || n.type == "sphere" || n.type == "shape" || n.type == "model";
        for (const auto& e : n.params.entries) {
            bool skip = false;
            for (const char* k : kTransformKeys) skip = skip || e.first == k;
            if (n.type == "light" && e.first == "dir") skip = true;
            if (!skip) t += e.first + " = " + e.second + "\n";
        }
        if (hasMatrix) {
            t += "matrix =";
            for (int i = 0; i < 16; ++i) t += (i ? ", " : " ") + fmt(n.world[i / 4][i % 4]);
            t += "\n";
        } else {
            if (n.type != "sound" || n.params.has("pos")) t += "pos = " + fmtVec(glm::vec3(n.world[3])) + "\n";
            if (n.type == "light") {
                const glm::vec3 d = n.params.getVec3("dir", glm::vec3(0.3f, -1.0f, -0.2f));  // wie Light::direction
                const glm::vec3 w = glm::mat3(n.world) * d;
                t += "dir = " + fmtVec(glm::length(w) > 1e-6f ? glm::normalize(w) : d) + "\n";
            }
        }
    }
    return t;
}
