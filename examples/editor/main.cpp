// Szenen-Editor: bearbeitet scenes/<name>.scene direkt als Text (Kommentare bleiben erhalten, nvim parallel moeglich).
//   editor [szene]         Standard: stadt   (externe Aenderungen, z.B. aus nvim, werden automatisch geladen)        editor --shot datei.ppm [szene]
// Maus links: auswaehlen / auf dem Boden ziehen.  Tab: Fluegkamera (WASD, Maus).  Entf: Element ausblenden.
// Strg+Z: rueckgaengig.  G: Raster wechseln.  Alles wird sofort gespeichert; "Prefab oeffnen" bearbeitet die eingesetzte Datei selbst.
// Bearbeitet wird immer der Abschnitt der Wurzelszene (bei Instanzen ganz, Aenderungen an Teilen = Overrides "teil.key = wert").
#include "Engine.h"

#include "resources/SceneText.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace {
std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", static_cast<double>(std::round(v * 1000.0f) / 1000.0f));
    return b;
}
std::string vec(const glm::vec3& v) { return num(v.x) + ", " + num(v.y) + ", " + num(v.z); }

// Wurzelelement eines Knotenpfads: "viertel#3/dach" -> "viertel"; rest = "dach"
void splitPath(const std::string& path, std::string& head, std::string& rest) {
    const size_t slash = path.find('/');
    head = path.substr(0, slash);
    rest = slash == std::string::npos ? std::string() : path.substr(slash + 1);
    const size_t hash = head.find('#');
    if (hash != std::string::npos) head.erase(hash);
    // Kopie-Nummern auch im Rest entfernen (Override gilt fuer alle Kopien)
    for (size_t h = rest.find('#'); h != std::string::npos; h = rest.find('#')) {
        size_t e = rest.find('/', h);
        rest.erase(h, e == std::string::npos ? std::string::npos : e - h);
    }
}

class Editor {
public:
    Editor(App& app, std::string scene) : app_(app) { open(std::move(scene), false); }

    bool open(const std::string& name, bool remember) {
        std::filesystem::path p;
        if (!app_.assets().resolve("scenes/" + name + ".scene", p)) {
            if (app_.assets().roots().empty()) return false;
            p = app_.assets().roots().back() / "scenes" / (name + ".scene");  // neue Szene im obersten Pack
            std::filesystem::create_directories(p.parent_path());
            std::ofstream(p) << "; neue Szene\n";
            LOG_INFO("Neue Szene: %s", p.string().c_str());
        }
        if (remember) back_.push_back(name_);
        name_ = name;
        path_ = p;
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        text_ = ss.str();
        undo_.clear();
        selected_.clear();
        picked_.clear();
        reload();
        return true;
    }

    // Von aussen geaendert (z.B. nvim): Text neu lesen. Undo bleibt, die Aenderung ist selbst ein Undo-Schritt.
    void externalChange() {
        std::ifstream f(path_, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        if (ss.str() != text_) {
            pushUndo(true);
            text_ = ss.str();
        }
        reload();
    }

    void frame() {
        App& a = app_;
        const bool ctrl = a.input().down(SDL_SCANCODE_LCTRL) || a.input().down(SDL_SCANCODE_RCTRL);
        if (!a.ui().wantsKeyboard()) {
            if (ctrl && a.input().pressed(SDL_SCANCODE_Z)) undo();
            if (a.input().pressed(SDL_SCANCODE_G)) snapIdx_ = (snapIdx_ + 1) % 4;
            if (a.input().pressed(SDL_SCANCODE_DELETE) && !selected_.empty()) edit([&] { scenetext::setKey(text_, selected_, "remove", "true"); });
        }
        scene_.draw(a);
        drawMarkers();
        interact();
        panels();
        if (!scene_.error().empty()) a.ui().text(300, 20, scene_.error(), {1, 0.4f, 0.3f, 1});
    }

private:
    float snap() const {
        static const float s[] = {0.0f, 0.25f, 0.5f, 1.0f};
        return s[snapIdx_];
    }
    float snapped(float v) const { return snap() > 0 ? std::round(v / snap()) * snap() : v; }

    void reload() {
        scene_.load(app_, name_, false);
    }
    void save() {
        std::ofstream(path_, std::ios::binary | std::ios::trunc) << text_;
        app_.assetsSynced();  // eigenes Schreiben nicht als externe Aenderung werten
        reload();
    }
    void undo() {
        if (undo_.empty()) return;
        text_ = undo_.back();
        undo_.pop_back();
        save();
    }
    void pushUndo(bool force = false) {
        if (!force && app_.time() - lastPush_ < 0.6 && !undo_.empty()) return;
        if (undo_.empty() || undo_.back() != text_) undo_.push_back(text_);
        if (undo_.size() > 100) undo_.erase(undo_.begin());
        lastPush_ = app_.time();
    }
    template <class F>
    void edit(F&& f, bool force = true) {
        pushUndo(force);
        f();
        save();
    }

    Config parsed() const {
        Config c;
        c.parse(text_);
        return c;
    }
    const Config::Section* sec(const Config& c) const { return selected_.empty() ? nullptr : c.find(selected_); }

    // Knoten, die zum ausgewaehlten Wurzelelement gehoeren
    bool inSelection(const SceneNode& n) const {
        std::string head, rest;
        splitPath(n.path, head, rest);
        return !selected_.empty() && sceneElementName(selected_) == head;
    }

    void drawMarkers() {
        for (const SceneNode& n : scene_.data().nodes) {
            const bool sel = inSelection(n);
            if (n.type == "light" || n.type == "particles" || n.type == "sound") {
                const glm::vec3 col = n.type == "light" ? glm::vec3(1, 0.9f, 0.3f) : n.type == "sound" ? glm::vec3(0.4f, 0.8f, 1) : glm::vec3(1, 0.5f, 0.2f);
                app_.shape(Shape::Sphere, Transform::at(glm::vec3(n.world[3])).size(sel ? 0.7f : 0.4f), "", col);
            }
            if (sel) app_.shape(Shape::Cube, glm::scale(n.world, glm::vec3(1.01f)), "wireframe", {1, 0.8f, 0.1f});
        }
    }

    const SceneNode* pick(const math::Ray& ray) const {
        const SceneNode* best = nullptr;
        float bestDist = 1e30f;
        for (const SceneNode& n : scene_.data().nodes) {
            glm::mat4 w = n.world;
            if (n.type == "light" || n.type == "particles" || n.type == "sound") w = Transform::at(glm::vec3(n.world[3])).size(0.7f);
            const glm::mat4 inv = glm::inverse(w);
            math::Ray local;
            local.origin = glm::vec3(inv * glm::vec4(ray.origin, 1.0f));
            const glm::vec3 d = glm::mat3(inv) * ray.dir;
            if (glm::length(d) < 1e-9f) continue;
            local.dir = glm::normalize(d);
            float t;
            if (!math::rayBox(local, glm::vec3(-0.5f), glm::vec3(0.5f), t)) continue;
            const float dist = glm::length(glm::vec3(w * glm::vec4(local.at(t), 1.0f)) - ray.origin);
            if (dist < bestDist) {
                bestDist = dist;
                best = &n;
            }
        }
        return best;
    }

    void interact() {
        App& a = app_;
        if (a.ui().wantsMouse() || a.window().mouseCaptured()) return;
        if (a.input().mousePressed(1)) {
            const math::Ray ray = a.mouseRay();
            if (const SceneNode* n = pick(ray)) {
                std::string head, rest;
                splitPath(n->path, head, rest);
                picked_ = n->path;
                // Abschnitt der Wurzelszene mit diesem Elementnamen
                selected_.clear();
                for (const std::string& s : scenetext::sectionNames(text_))
                    if (sceneElementName(s) == head && !sceneIsType(s, "scene")) {
                        selected_ = s;
                        break;
                    }
                if (selected_.empty()) picked_.clear();  // z.B. aus [env]-losen Quellen - nicht editierbar
                if (!selected_.empty()) {
                    const Config c = parsed();
                    const glm::vec3 pos = c.find(selected_) ? c.find(selected_)->getVec3("pos") : glm::vec3(0.0f);
                    const auto hit = math::rayPlaneHit(ray, glm::vec3(0, pos.y, 0), glm::vec3(0, 1, 0));
                    grab_ = hit ? pos - *hit : glm::vec3(0.0f);
                    dragging_ = hit.has_value();
                    dragStart_ = false;
                }
            } else {
                selected_.clear();
                picked_.clear();
            }
        }
        if (dragging_ && a.input().mouseDown(1) && !selected_.empty()) {
            const Config c = parsed();
            const Config::Section* s = sec(c);
            const float y = s ? s->getVec3("pos").y : 0.0f;
            if (const auto p = math::rayPlaneHit(a.mouseRay(), glm::vec3(0, y, 0), glm::vec3(0, 1, 0))) {
                glm::vec3 np = *p + grab_;
                np.x = snapped(np.x);
                np.z = snapped(np.z);
                if (!s || glm::distance(np, s->getVec3("pos")) > 1e-4f) {
                    if (!dragStart_) pushUndo(true), dragStart_ = true;
                    scenetext::setKey(text_, selected_, "pos", vec(np));
                    save();
                }
            }
        }
        if (a.input().mouseReleased(1)) dragging_ = false;
    }

    // Name fuer neue Elemente eindeutig machen
    std::string freshName(const std::string& type, const std::string& base) const {
        const std::vector<std::string> names = scenetext::sectionNames(text_);
        for (int i = 1;; ++i) {
            const std::string n = type + " " + base + (i > 1 ? "_" + std::to_string(i) : "");
            if (std::find(names.begin(), names.end(), n) == names.end()) return n;
        }
    }
    glm::vec3 placeAhead() const {
        const glm::vec3 fwd = -glm::vec3(glm::inverse(app_.view())[2]);
        glm::vec3 p = app_.camera.pos + fwd * 8.0f;
        p.y = 0.0f;
        return {snapped(p.x), 0.0f, snapped(p.z)};
    }
    void add(const std::string& type, const std::string& base, std::vector<std::pair<std::string, std::string>> e) {
        const std::string h = freshName(type, base);
        edit([&] { scenetext::appendSection(text_, h, e); });
        selected_ = h;
    }

    void scaleSelected(float f) {
        const Config c = parsed();
        const Config::Section* s = sec(c);
        if (!s) return;
        const std::string type = s->name.substr(0, s->name.find(' '));
        const char* key = type == "sphere" ? "diameter" : type == "model" ? "scale" : type == "instance" ? "scale" : "size";
        glm::vec3 v(1.0f);
        if (s->has(key)) {
            std::string raw = s->getString(key);
            if (raw.find(',') == std::string::npos && raw.find(' ') == std::string::npos) v = glm::vec3(std::strtof(raw.c_str(), nullptr));
            else v = s->getVec3(key, v);
        }
        v *= f;
        edit([&] { scenetext::setKey(text_, selected_, key, std::string(key) == "diameter" ? num(v.x) : vec(v)); }, false);
    }

    void panels() {
        App& a = app_;
        Ui& ui = a.ui();
        int pw = 0, ph = 0;
        a.window().pixelSize(pw, ph);
        const float W = static_cast<float>(pw) / a.window().pixelScale();
        ui.begin(a.input(), a.window().pixelScale());

        const Config c = parsed();
        ui.panel("Szene: " + name_, 12, 12, 250);
        if (!back_.empty() && ui.button("< Zurueck zu " + back_.back())) {
            const std::string b = back_.back();
            back_.pop_back();
            open(b, false);
        }
        ui.label("Raster (G): " + (snap() > 0 ? num(snap()) : std::string("aus")) + "   Undo: " + std::to_string(undo_.size()), true);
        if (ui.button("Rueckgaengig")) undo();
        int shown = 0;
        for (const Config::Section& s : c.sections()) {
            if (sceneIsType(s.name, "scene")) continue;
            if (shown++ >= 14) {
                ui.label("... (" + std::to_string(c.sections().size()) + " Abschnitte)", true);
                break;
            }
            const bool hidden = s.getBool("remove", false);
            if (ui.button((s.name == selected_ ? "> " : "") + s.name + (hidden ? " (aus)" : ""))) {
                selected_ = s.name;
                picked_.clear();
            }
        }
        ui.separator();
        if (ui.button("+ Box")) add("box", "box", {{"pos", vec(placeAhead() + glm::vec3(0, 0.5f, 0))}, {"size", "1, 1, 1"}, {"texture", "crate"}});
        if (ui.button("+ Kugel")) add("sphere", "kugel", {{"pos", vec(placeAhead() + glm::vec3(0, 0.5f, 0))}, {"diameter", "1"}});
        if (ui.button("+ Kegel")) add("shape", "kegel", {{"shape", "cone"}, {"pos", vec(placeAhead() + glm::vec3(0, 0.5f, 0))}, {"size", "1, 1, 1"}});
        if (ui.button("+ Licht")) add("light", "licht", {{"type", "point"}, {"pos", vec(placeAhead() + glm::vec3(0, 3, 0))}, {"intensity", "20"}});
        ui.label("Prefab einsetzen (Name + Enter):", true);
        if (ui.textField("prefab", prefabName_) && !prefabName_.empty()) {
            if (a.assets().exists("scenes/" + prefabName_ + ".scene") && prefabName_ != name_)
                add("instance", prefabName_, {{"scene", prefabName_}, {"pos", vec(placeAhead())}});
            else LOG_WARN("Prefab nicht gefunden (oder die Szene selbst): %s", prefabName_.c_str());
            prefabName_.clear();
        }
        ui.endPanel();

        const Config::Section* s = sec(c);
        const bool spatial = s && !sceneIsType(s->name, "env") && !sceneIsType(s->name, "post") && !sceneIsType(s->name, "camera");
        if (spatial) {
            ui.panel("Eigenschaften: " + s->name, W - 302, 12, 290);
            glm::vec3 pos = s->getVec3("pos");
            bool ch = false;
            ch |= ui.slider("x " + num(pos.x), pos.x, -60.0f, 60.0f);
            ch |= ui.slider("y " + num(pos.y), pos.y, -5.0f, 30.0f);
            ch |= ui.slider("z " + num(pos.z), pos.z, -60.0f, 60.0f);
            float yaw = s->getFloat("yaw");
            const bool cy = ui.slider("yaw " + num(yaw), yaw, -180.0f, 180.0f);
            if (ch || cy) {
                pushUndo();
                if (ch) scenetext::setKey(text_, selected_, "pos", vec({snapped(pos.x), snapped(pos.y), snapped(pos.z)}));
                if (cy) scenetext::setKey(text_, selected_, "yaw", num(std::round(yaw / 5.0f) * 5.0f));
                save();
            }
            if (ui.button("Groesser")) scaleSelected(1.1f);
            if (ui.button("Kleiner")) scaleSelected(1.0f / 1.1f);
            if (ui.button("Duplizieren")) {
                std::vector<std::pair<std::string, std::string>> e = s->entries;
                const std::string type = s->name.substr(0, s->name.find(' '));
                std::string base = sceneElementName(s->name);
                const std::string h = freshName(type, base);
                bool hasPos = false;
                for (auto& kv : e)
                    if (kv.first == "pos") {
                        kv.second = vec(s->getVec3("pos") + glm::vec3(2.0f, 0, 0));
                        hasPos = true;
                    }
                if (!hasPos) e.emplace_back("pos", "2, 0, 0");
                edit([&] { scenetext::appendSection(text_, h, e); });
                selected_ = h;
            }
            if (s->getBool("remove", false)) {
                if (ui.button("Wiederherstellen")) edit([&] { scenetext::removeKey(text_, selected_, "remove"); });
            } else if (ui.button("Ausblenden (Entf)")) {
                edit([&] { scenetext::setKey(text_, selected_, "remove", "true"); });
            }
            if (sceneIsType(s->name, "instance") && ui.button("Prefab oeffnen: " + s->getString("scene"))) {
                const std::string target = s->getString("scene");
                if (!target.empty() && target.find(',') == std::string::npos) open(target, true);
            }
            // Farbe: bei einem Teil einer Instanz als Override "teil.color"
            std::string head, rest;
            if (!picked_.empty()) splitPath(picked_, head, rest);
            const SceneNode* pn = nullptr;
            for (const SceneNode& n : scene_.data().nodes)
                if (n.path == picked_) pn = &n;
            if (pn && !sceneIsType(s->name, "light")) {
                ui.separator();
                ui.label("Farbe von " + (rest.empty() ? head : rest), true);
                glm::vec3 col = pn->params.getVec3("color", glm::vec3(1.0f));
                bool cc = ui.slider("r", col.r, 0.0f, 1.0f);
                cc |= ui.slider("g", col.g, 0.0f, 1.0f);
                cc |= ui.slider("b", col.b, 0.0f, 1.0f);
                if (cc) {
                    pushUndo();
                    scenetext::setKey(text_, selected_, rest.empty() ? "color" : rest + ".color", vec(col));
                    save();
                }
                if (!rest.empty()) ui.label("= Override in diesem Abschnitt", true);
            }
            ui.endPanel();
        }
        a.drawConsole(520.0f);
        ui.end();
    }

    App& app_;
    SceneFile scene_;
    std::string name_, text_, selected_, picked_, prefabName_;
    std::filesystem::path path_;
    std::vector<std::string> undo_, back_;
    double lastPush_ = -10.0;
    int snapIdx_ = 2;
    glm::vec3 grab_{0.0f};
    bool dragging_ = false, dragStart_ = false;
};
}  // namespace

int main(int argc, char** argv) {
    const char* shot = (argc > 2 && !std::strcmp(argv[1], "--shot")) ? argv[2] : nullptr;
    const char* name = shot ? (argc > 3 ? argv[3] : "stadt") : (argc > 1 ? argv[1] : "stadt");
    int frames = 0;
    try {
        App app("Editor");
        Editor ed(app, name);
        FlyCamera fly;
        app.debugTitle = true;
        if (!shot) app.watchAssets(true);
        while (app.frame()) {
            if (app.pressed("quit")) break;
            if (app.pollReload()) ed.externalChange();
            if (!app.ui().wantsKeyboard()) fly.update(app);
            ed.frame();
            if (shot && ++frames == 3) {
                app.screenshot(shot);
                break;
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR("%s", e.what());
        return 1;
    }
}
