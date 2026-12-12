#include "core/Console.h"

#include "core/Log.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>

namespace {
bool parseBool(const std::string& s, bool& out) {
    if (s == "1" || s == "true" || s == "an" || s == "on" || s == "ja") return out = true, true;
    if (s == "0" || s == "false" || s == "aus" || s == "off" || s == "nein") return out = false, true;
    return false;
}
std::string fmtFloat(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", static_cast<double>(v));
    return b;
}
}  // namespace

Console::Console() {
    command("help", "help [befehl]  Befehle auflisten", [this](const std::vector<std::string>& a) {
        if (!a.empty()) {
            const auto it = entries_.find(a[0]);
            return it == entries_.end() ? "unbekannt: " + a[0] : it->second.help;
        }
        std::string out;
        for (const auto& kv : entries_) out += (out.empty() ? "" : ", ") + kv.first;
        return out;
    });
    command("clear", "clear  Ausgabe leeren", [this](const std::vector<std::string>&) {
        log_.clear();
        return std::string();
    });
}

void Console::command(const std::string& name, const std::string& help, Handler fn) { entries_[name] = Entry{help, std::move(fn)}; }

void Console::addVar(const std::string& name, const std::string& help, std::function<std::string()> get,
                     std::function<std::string(const std::string&)> set) {
    entries_[name] = Entry{help.empty() ? name + " [wert]  Variable" : help, [name, get, set](const std::vector<std::string>& a) {
                               if (a.empty()) return name + " = " + get();
                               const std::string err = set(a[0]);
                               return err.empty() ? name + " = " + get() : err;
                           }};
}

void Console::variable(const std::string& name, float* v, const std::string& help) {
    addVar(name, help, [v] { return fmtFloat(*v); }, [v](const std::string& s) {
        char* end = nullptr;
        const float f = std::strtof(s.c_str(), &end);
        if (end == s.c_str() || *end) return "keine Zahl: " + s;
        *v = f;
        return std::string();
    });
}
void Console::variable(const std::string& name, int* v, const std::string& help) {
    addVar(name, help, [v] { return std::to_string(*v); }, [v](const std::string& s) {
        char* end = nullptr;
        const long n = std::strtol(s.c_str(), &end, 10);
        if (end == s.c_str() || *end) return "keine ganze Zahl: " + s;
        *v = static_cast<int>(n);
        return std::string();
    });
}
void Console::variable(const std::string& name, bool* v, const std::string& help) {
    addVar(name, help, [v] { return std::string(*v ? "an" : "aus"); }, [v](const std::string& s) {
        bool b;
        if (!parseBool(s, b)) return "erwartet an/aus (oder 1/0): " + s;
        *v = b;
        return std::string();
    });
}
void Console::variable(const std::string& name, std::string* v, const std::string& help) {
    addVar(name, help, [v] { return *v; }, [v](const std::string& s) {
        *v = s;
        return std::string();
    });
}

std::vector<std::string> Console::split(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool inQuote = false, have = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (inQuote) {
            if (c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) cur += line[++i];
            else if (c == '"') inQuote = false;
            else cur += c;
        } else if (c == '"') {
            inQuote = true;
            have = true;
        } else if (c == ' ' || c == '\t') {
            if (have || !cur.empty()) out.push_back(cur);
            cur.clear();
            have = false;
        } else {
            cur += c;
        }
    }
    if (have || !cur.empty()) out.push_back(cur);
    return out;
}

void Console::print(const std::string& text) {
    size_t a = 0;
    while (a <= text.size()) {
        size_t e = text.find('\n', a);
        if (e == std::string::npos) e = text.size();
        log_.push_back(text.substr(a, e - a));
        a = e + 1;
    }
    if (log_.size() > 200) log_.erase(log_.begin(), log_.begin() + static_cast<long>(log_.size() - 200));
}

std::string Console::execute(const std::string& line) {
    std::vector<std::string> words = split(line);
    if (words.empty()) return std::string();
    print("> " + line);
    history_.push_back(line);
    if (history_.size() > 50) history_.erase(history_.begin());
    historyPos_ = -1;
    const std::string name = words[0];
    words.erase(words.begin());
    const auto it = entries_.find(name);
    std::string out;
    if (it == entries_.end()) {
        out = "unbekannter Befehl: " + name;
        const std::vector<std::string> c = complete(name);
        if (!c.empty()) out += " (meintest du: " + c[0] + "?)";
    } else {
        try {
            out = it->second.fn(words);
        } catch (const std::exception& e) {
            out = std::string("Fehler: ") + e.what();
        }
    }
    if (!out.empty()) print(out);
    return out;
}

std::vector<std::string> Console::names() const {
    std::vector<std::string> out;
    for (const auto& kv : entries_) out.push_back(kv.first);
    return out;
}

std::vector<std::string> Console::complete(const std::string& prefix) const {
    std::vector<std::string> out;
    for (const auto& kv : entries_)
        if (kv.first.compare(0, prefix.size(), prefix) == 0) out.push_back(kv.first);
    return out;
}

void Console::historyStep(int direction) {
    if (history_.empty()) return;
    if (historyPos_ < 0) historyPos_ = static_cast<int>(history_.size());
    historyPos_ = std::clamp(historyPos_ + direction, 0, static_cast<int>(history_.size()));
    input = historyPos_ >= static_cast<int>(history_.size()) ? std::string() : history_[static_cast<size_t>(historyPos_)];
}
