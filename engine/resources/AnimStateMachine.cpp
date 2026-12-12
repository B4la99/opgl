#include "resources/AnimStateMachine.h"

#include "core/Config.h"

#include <cstdlib>

namespace {
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t") - a + 1);
}
std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t c = s.find(',', a);
        if (c == std::string::npos) c = s.size();
        const std::string p = trim(s.substr(a, c - a));
        if (!p.empty()) out.push_back(p);
        a = c + 1;
    }
    return out;
}
}  // namespace

bool AnimStateMachine::load(const std::string& text, std::string& error) {
    states_.clear();
    transitions_.clear();
    values_.clear();
    triggers_.clear();
    Config cfg;
    cfg.parse(text);
    auto stateIndex = [&](const std::string& n) {
        for (size_t i = 0; i < states_.size(); ++i)
            if (states_[i].name == n) return static_cast<int>(i);
        return -1;
    };
    for (const Config::Section& s : cfg.sections()) {
        if (s.name.rfind("state ", 0) != 0) continue;
        State st;
        st.name = trim(s.name.substr(6));
        st.clip = s.getString("clip", st.name);
        st.loop = s.getBool("loop", true);
        st.speed = s.getFloat("speed", 1.0f);
        if (st.name.empty() || stateIndex(st.name) >= 0) {
            error = "Zustand fehlt oder doppelt: [" + s.name + "]";
            return false;
        }
        states_.push_back(st);
    }
    if (states_.empty()) {
        error = "keine [state ...] Abschnitte";
        return false;
    }
    float defaultFade = 0.15f;
    if (const Config::Section* m = cfg.find("machine")) {
        defaultFade = m->getFloat("fade", defaultFade);
        if (m->has("start")) {
            start_ = stateIndex(m->getString("start"));
            if (start_ < 0) {
                error = "unbekannter Startzustand: " + m->getString("start");
                return false;
            }
        }
    } else {
        start_ = 0;
    }
    for (const Config::Section& s : cfg.sections()) {
        if (s.name != "transition") continue;
        Transition t;
        const std::string from = trim(s.getString("from", "*"));
        if (from != "*")
            for (const std::string& f : splitComma(from)) {
                const int i = stateIndex(f);
                if (i < 0) {
                    error = "Transition: unbekanntes from '" + f + "'";
                    return false;
                }
                t.from.push_back(i);
            }
        t.to = stateIndex(trim(s.getString("to")));
        if (t.to < 0) {
            error = "Transition: unbekanntes to '" + s.getString("to") + "'";
            return false;
        }
        t.fade = s.getFloat("fade", defaultFade);
        const std::string when = trim(s.getString("when"));
        if (when.empty()) {
            error = "Transition nach '" + s.getString("to") + "' ohne when";
            return false;
        }
        if (when == "finished") {
            t.op = Op::Finished;
        } else {
            static const struct { const char* sym; Op op; } ops[] = {{">=", Op::GreaterEq}, {"<=", Op::LessEq}, {">", Op::Greater}, {"<", Op::Less}};
            bool found = false;
            for (const auto& o : ops) {
                const size_t p = when.find(o.sym);
                if (p == std::string::npos) continue;
                t.param = trim(when.substr(0, p));
                const std::string v = trim(when.substr(p + std::char_traits<char>::length(o.sym)));
                char* end = nullptr;
                t.value = std::strtof(v.c_str(), &end);
                if (t.param.empty() || end == v.c_str() || *end) {
                    error = "when nicht lesbar: '" + when + "'";
                    return false;
                }
                t.op = o.op;
                found = true;
                break;
            }
            if (!found) {
                if (when[0] == '!') {
                    t.op = Op::NotBool;
                    t.param = trim(when.substr(1));
                } else {
                    t.op = Op::Bool;
                    t.param = when;
                }
                if (t.param.empty()) {
                    error = "when nicht lesbar: '" + when + "'";
                    return false;
                }
            }
        }
        transitions_.push_back(std::move(t));
    }
    current_ = start_;
    fade_ = defaultFade;
    return true;
}

void AnimStateMachine::reset() {
    current_ = start_;
    triggers_.clear();
}

bool AnimStateMachine::matches(const Transition& t, bool finished) const {
    if (!t.from.empty()) {
        bool ok = false;
        for (int f : t.from) ok = ok || f == current_;
        if (!ok) return false;
    }
    if (t.to == current_) return false;  // keine Selbst-Uebergaenge (sonst Neustart jedes Frame)
    auto value = [&](const std::string& n) {
        const auto it = values_.find(n);
        return it == values_.end() ? 0.0f : it->second;
    };
    switch (t.op) {
        case Op::Finished: return finished;
        case Op::Bool: return value(t.param) != 0.0f || triggers_.count(t.param) > 0;
        case Op::NotBool: return value(t.param) == 0.0f && triggers_.count(t.param) == 0;
        case Op::Greater: return value(t.param) > t.value;
        case Op::Less: return value(t.param) < t.value;
        case Op::GreaterEq: return value(t.param) >= t.value;
        case Op::LessEq: return value(t.param) <= t.value;
    }
    return false;
}

bool AnimStateMachine::update(bool clipFinished) {
    bool changed = false;
    for (const Transition& t : transitions_) {
        if (!matches(t, clipFinished)) continue;
        current_ = t.to;
        fade_ = t.fade;
        changed = true;
        break;
    }
    triggers_.clear();  // Trigger gelten nur fuer dieses update
    return changed;
}
