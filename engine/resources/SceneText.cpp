#include "resources/SceneText.h"

namespace scenetext {
namespace {
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return std::string();
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

struct Lines {
    std::vector<std::string> v;
    std::string eol = "\n";
    bool finalEol = true;

    explicit Lines(const std::string& text) {
        if (text.find("\r\n") != std::string::npos) eol = "\r\n";
        size_t pos = 0;
        while (pos < text.size()) {
            size_t e = text.find('\n', pos);
            const bool has = e != std::string::npos;
            if (!has) e = text.size();
            std::string line = text.substr(pos, e - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            v.push_back(std::move(line));
            finalEol = has;
            pos = e + 1;
        }
    }
    std::string join() const {
        std::string out;
        for (size_t i = 0; i < v.size(); ++i) {
            out += v[i];
            if (i + 1 < v.size() || finalEol) out += eol;
        }
        return out;
    }
};

bool isHeader(const std::string& line, std::string* name = nullptr) {
    const std::string t = trim(line);
    if (t.empty() || t[0] != '[') return false;
    const size_t c = t.find(']');
    if (c == std::string::npos) return false;
    if (name) *name = trim(t.substr(1, c - 1));
    return true;
}

// Zeilenbereich [begin, end) der Eintraege eines Abschnitts (begin = Zeile nach dem Header)
bool findSection(const Lines& l, const std::string& section, size_t& begin, size_t& end) {
    std::string n;
    for (size_t i = 0; i < l.v.size(); ++i) {
        if (!isHeader(l.v[i], &n) || n != section) continue;
        begin = i + 1;
        end = begin;
        while (end < l.v.size() && !isHeader(l.v[end])) ++end;
        return true;
    }
    return false;
}

// Zeile i ist "key = ..."? Gibt Position von '=' zurueck oder npos.
size_t keyLine(const std::string& line, const std::string& key) {
    const std::string t = trim(line);
    if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') return std::string::npos;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return std::string::npos;
    return trim(line.substr(0, eq)) == key ? eq : std::string::npos;
}
}  // namespace

std::vector<std::string> sectionNames(const std::string& text) {
    std::vector<std::string> out;
    std::string n;
    for (const std::string& line : Lines(text).v)
        if (isHeader(line, &n)) out.push_back(n);
    return out;
}

bool hasSection(const std::string& text, const std::string& section) {
    for (const std::string& n : sectionNames(text))
        if (n == section) return true;
    return false;
}

bool setKey(std::string& text, const std::string& section, const std::string& key, const std::string& value) {
    Lines l(text);
    size_t b, e;
    if (!findSection(l, section, b, e)) return false;
    size_t lastEntry = b;  // Einfuegepunkt: hinter der letzten Eintragszeile (Kommentare/Leerzeilen am Ende bleiben unten)
    for (size_t i = b; i < e; ++i) {
        const size_t eq = keyLine(l.v[i], key);
        if (eq != std::string::npos) {
            const std::string old = l.v[i].substr(eq + 1);
            const size_t cm = old.find(" ;");
            l.v[i] = l.v[i].substr(0, eq) + "= " + value + (cm == std::string::npos ? "" : old.substr(cm));
            text = l.join();
            return true;
        }
        const std::string t = trim(l.v[i]);
        if (!t.empty() && t[0] != ';' && t[0] != '#') lastEntry = i + 1;
    }
    l.v.insert(l.v.begin() + static_cast<long>(lastEntry), key + " = " + value);
    text = l.join();
    return true;
}

bool removeKey(std::string& text, const std::string& section, const std::string& key) {
    Lines l(text);
    size_t b, e;
    if (!findSection(l, section, b, e)) return false;
    for (size_t i = b; i < e; ++i)
        if (keyLine(l.v[i], key) != std::string::npos) {
            l.v.erase(l.v.begin() + static_cast<long>(i));
            text = l.join();
            return true;
        }
    return false;
}

void appendSection(std::string& text, const std::string& header, const std::vector<std::pair<std::string, std::string>>& entries) {
    const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    if (!text.empty() && text.back() != '\n') text += eol;
    text += eol + "[" + header + "]" + eol;
    for (const auto& e : entries) text += e.first + " = " + e.second + eol;
}

}  // namespace scenetext
