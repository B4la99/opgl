#include "resources/ShaderSource.h"

#include <vector>

namespace {

bool expand(const AssetFiles& assets, const std::string& file, std::string& out, std::vector<std::string>& stack, std::string& error) {
    for (const std::string& f : stack)
        if (f == file) {
            error = "Shader #include ist ein Kreis: " + file;
            return false;
        }
    if (stack.size() >= 8) {
        error = "Shader #include zu tief verschachtelt: " + file;
        return false;
    }
    std::string text;
    if (!assets.readText(file, text)) {
        error = "Shader-Datei fehlt: " + file;
        return false;
    }
    stack.push_back(file);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t inc = line.find("#include");
        if (inc != std::string::npos && line.find_first_not_of(" \t") == inc) {
            const size_t a = line.find('"', inc);
            const size_t b = a == std::string::npos ? a : line.find('"', a + 1);
            if (b == std::string::npos) {
                error = file + ": #include ohne Dateinamen in Anfuehrungszeichen";
                return false;
            }
            if (!expand(assets, "shaders/" + line.substr(a + 1, b - a - 1), out, stack, error)) return false;
        } else {
            out += line;
            out += '\n';
        }
    }
    stack.pop_back();
    return true;
}

}  // namespace

bool expandShaderSource(const AssetFiles& assets, const std::string& file, std::string& out, std::string& error) {
    std::vector<std::string> stack;
    return expand(assets, file, out, stack, error);
}
