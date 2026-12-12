#include "ui/Ui.h"

#include "core/Config.h"
#include "core/Log.h"

#include <algorithm>
#include <cstdio>
#include <functional>

namespace {
glm::vec4 parseColor(const Config::Section& s, const std::string& key, const glm::vec4& def) {
    const std::string v = s.getString(key, "");
    if (v.empty()) return def;
    float f[4] = {def.x, def.y, def.z, def.w};
    if (std::sscanf(v.c_str(), "%f , %f , %f , %f", &f[0], &f[1], &f[2], &f[3]) < 3) return def;
    return glm::vec4(f[0], f[1], f[2], f[3]);
}
}  // namespace

Ui::Ui(Renderer& renderer, Resources& resources, const AssetFiles& assets) : renderer_(renderer), resources_(resources), assets_(assets) {
    loadTheme();
}

void Ui::loadTheme() {
    Theme t;
    std::string text;
    Config cfg;
    if (assets_.readText("config/theme.ini", text)) cfg.parse(text);
    if (const Config::Section* s = cfg.find("theme")) {
        t.fontFile = s->getString("font", t.fontFile);
        t.fontSize = s->getFloat("font_size", t.fontSize);
        t.padding = s->getFloat("padding", t.padding);
        t.spacing = s->getFloat("spacing", t.spacing);
        t.rowHeight = s->getFloat("row_height", t.rowHeight);
        t.text = parseColor(*s, "text", t.text);
        t.textDim = parseColor(*s, "text_dim", t.textDim);
        t.panel = parseColor(*s, "panel", t.panel);
        t.panelTitle = parseColor(*s, "panel_title", t.panelTitle);
        t.widget = parseColor(*s, "widget", t.widget);
        t.widgetHover = parseColor(*s, "widget_hover", t.widgetHover);
        t.widgetActive = parseColor(*s, "widget_active", t.widgetActive);
        t.accent = parseColor(*s, "accent", t.accent);
    }
    theme = t;
    font_ = resources_.font(theme.fontFile, theme.fontSize);
}

void Ui::begin(const Input& input, float pixelScale) {
    if (!font_) font_ = resources_.font(theme.fontFile, theme.fontSize);  // nach Resources::clear
    input_ = &input;
    mouse_ = glm::vec2(input.mouseX(), input.mouseY()) * pixelScale;
    down_ = input.mouseDown(1);
    pressed_ = input.mousePressed(1);
    released_ = input.mouseReleased(1);
    typed_ = input.typed();
    enter_ = input.pressed(SDL_SCANCODE_RETURN) || input.pressed(SDL_SCANCODE_KP_ENTER);
    backspace_ = input.pressed(SDL_SCANCODE_BACKSPACE);
    cmds_.clear();
    hot_ = 0;
    if (!down_ && !released_) active_ = 0;
    lastPanelRects_ = panelRects_;
    panelRects_.clear();
    overPanel_ = false;
    for (const glm::vec4& r : lastPanelRects_)
        if (hover(r)) overPanel_ = true;
}

unsigned Ui::idFor(const std::string& label) const {
    return (static_cast<unsigned>(std::hash<std::string>{}(label)) ^ (panelId_ * 2654435761u)) | 1u;
}

bool Ui::hover(const glm::vec4& r) const {
    return mouse_.x >= r.x && mouse_.y >= r.y && mouse_.x < r.x + r.z && mouse_.y < r.y + r.w;
}

glm::vec4 Ui::nextRow(float height) {
    const glm::vec4 r(panelPos_.x + theme.padding, cursorY_, panelWidth_ - theme.padding * 2.0f, height);
    cursorY_ += height + theme.spacing;
    return r;
}

void Ui::rect(float x, float y, float w, float h, const glm::vec4& color) {
    Cmd c;
    c.type = Cmd::Type::Rect;
    c.rect = {x, y, w, h};
    c.color = color;
    cmds_.push_back(std::move(c));
}

void Ui::text(float x, float y, const std::string& t, const glm::vec4& color) {
    Cmd c;
    c.type = Cmd::Type::Text;
    c.rect = {x, y, 0, 0};
    c.color = color;
    c.text = t;
    cmds_.push_back(std::move(c));
}

void Ui::panel(const std::string& title, float x, float y, float width) {
    inPanel_ = true;
    panelPos_ = {x, y};
    panelWidth_ = width;
    panelId_ = idFor(title) ;
    const float titleH = theme.rowHeight;
    panelBg_ = cmds_.size();
    rect(x, y, width, 10.0f, theme.panel);  // Hoehe wird in endPanel gesetzt
    panelTitleBg_ = cmds_.size();
    rect(x, y, width, titleH, theme.panelTitle);
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    text(x + theme.padding, y + (titleH - fh) * 0.5f, title, theme.text);
    cursorY_ = y + titleH + theme.padding;
}

void Ui::endPanel() {
    if (!inPanel_) return;
    const float h = cursorY_ - panelPos_.y + theme.padding - theme.spacing;
    cmds_[panelBg_].rect = {panelPos_.x, panelPos_.y, panelWidth_, h};
    panelRects_.push_back(cmds_[panelBg_].rect);
    inPanel_ = false;
}

void Ui::label(const std::string& t, bool dim) {
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    const glm::vec4 r = nextRow(fh);
    text(r.x, r.y, t, dim ? theme.textDim : theme.text);
}

void Ui::separator() {
    const glm::vec4 r = nextRow(2.0f);
    rect(r.x, r.y, r.z, 1.0f, theme.textDim * glm::vec4(1, 1, 1, 0.5f));
}

bool Ui::button(const std::string& label) {
    const unsigned id = idFor(label);
    const glm::vec4 r = nextRow(theme.rowHeight);
    const bool over = hover(r);
    if (over) hot_ = id;
    if (over && pressed_) active_ = id;
    const bool clicked = over && released_ && active_ == id;
    const glm::vec4 col = (active_ == id && down_) ? theme.widgetActive : over ? theme.widgetHover : theme.widget;
    rect(r.x, r.y, r.z, r.w, col);
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    const float tw = font_ ? font_->width(label) : 0.0f;
    text(r.x + (r.z - tw) * 0.5f, r.y + (r.w - fh) * 0.5f, label, theme.text);
    return clicked;
}

bool Ui::checkbox(const std::string& label, bool& value) {
    const unsigned id = idFor(label);
    const glm::vec4 r = nextRow(theme.rowHeight);
    const bool over = hover(r);
    if (over) hot_ = id;
    bool changed = false;
    if (over && pressed_) {
        value = !value;
        changed = true;
    }
    const float box = r.w < 0 ? 0 : theme.rowHeight - 8.0f;
    rect(r.x, r.y + 4.0f, box, box, over ? theme.widgetHover : theme.widget);
    if (value) rect(r.x + 4.0f, r.y + 8.0f, box - 8.0f, box - 8.0f, theme.accent);
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    text(r.x + box + 8.0f, r.y + (r.w - fh) * 0.5f, label, theme.text);
    return changed;
}

bool Ui::slider(const std::string& label, float& value, float mn, float mx) {
    const unsigned id = idFor(label);
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    const glm::vec4 lr = nextRow(fh);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", value);
    text(lr.x, lr.y, label, theme.text);
    const float vw = font_ ? font_->width(buf) : 0.0f;
    text(lr.x + lr.z - vw, lr.y, buf, theme.textDim);

    const glm::vec4 r = nextRow(theme.rowHeight * 0.6f);
    const bool over = hover(r);
    if (over) hot_ = id;
    if (over && pressed_) active_ = id;
    bool changed = false;
    if (active_ == id && down_) {
        const float t = std::clamp((mouse_.x - r.x) / std::max(r.z, 1.0f), 0.0f, 1.0f);
        const float nv = mn + (mx - mn) * t;
        if (nv != value) {
            value = nv;
            changed = true;
        }
    }
    rect(r.x, r.y, r.z, r.w, theme.widget);
    const float t = mx > mn ? std::clamp((value - mn) / (mx - mn), 0.0f, 1.0f) : 0.0f;
    rect(r.x, r.y, r.z * t, r.w, active_ == id ? theme.widgetActive : theme.accent);
    return changed;
}

bool Ui::textField(const std::string& idLabel, std::string& value) {
    const unsigned id = idFor(idLabel);
    const glm::vec4 r = nextRow(theme.rowHeight);
    const bool over = hover(r);
    if (over) hot_ = id;
    if (over && pressed_) focus_ = id;
    bool submitted = false;
    if (focus_ == id) {
        value += typed_;
        if (backspace_ && !value.empty()) {
            size_t n = value.size() - 1;
            while (n > 0 && (static_cast<unsigned char>(value[n]) & 0xC0) == 0x80) --n;  // UTF-8-Zeichen als Ganzes
            value.erase(n);
        }
        if (enter_) {
            submitted = true;
            focus_ = 0;
        }
    }
    rect(r.x, r.y, r.z, r.w, focus_ == id ? theme.widgetHover : theme.widget);
    if (focus_ == id) rect(r.x, r.y + r.w - 2.0f, r.z, 2.0f, theme.accent);
    const float fh = font_ ? font_->lineHeight() : theme.fontSize;
    std::string shown = value;
    if (focus_ == id) shown += "|";
    text(r.x + 6.0f, r.y + (r.w - fh) * 0.5f, shown.empty() ? idLabel : shown, shown.empty() ? theme.textDim : theme.text);
    return submitted;
}

void Ui::progress(float fraction, const std::string& t) {
    const glm::vec4 r = nextRow(theme.rowHeight * 0.75f);
    rect(r.x, r.y, r.z, r.w, theme.widget);
    rect(r.x, r.y, r.z * std::clamp(fraction, 0.0f, 1.0f), r.w, theme.accent);
    if (!t.empty()) {
        const float fh = font_ ? font_->lineHeight() : theme.fontSize;
        const float tw = font_ ? font_->width(t) : 0.0f;
        text(r.x + (r.z - tw) * 0.5f, r.y + (r.w - fh) * 0.5f, t, theme.text);
    }
}

void Ui::image(const Texture& tex, float w, float h) {
    const glm::vec4 r = nextRow(h);
    Cmd c;
    c.type = Cmd::Type::Image;
    c.rect = {r.x, r.y, w, h};
    c.texture = &tex;
    cmds_.push_back(std::move(c));
}

void Ui::end() {
    if (inPanel_) endPanel();
    if (pressed_ && hot_ == 0) focus_ = 0;  // Klick ins Leere: Textfeld verliert den Fokus
    renderer_.beginHud();
    for (const Cmd& c : cmds_) {
        switch (c.type) {
            case Cmd::Type::Rect: renderer_.hudRect(c.rect.x, c.rect.y, c.rect.z, c.rect.w, c.color); break;
            case Cmd::Type::Text:
                if (font_) renderer_.hudText(*font_, c.rect.x, c.rect.y, c.text, c.color);
                break;
            case Cmd::Type::Image: renderer_.hudImage(*c.texture, c.rect.x, c.rect.y, c.rect.z, c.rect.w); break;
        }
    }
    renderer_.endHud();
}
