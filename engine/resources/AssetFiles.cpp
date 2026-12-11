#include "resources/AssetFiles.h"

#include "core/Log.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;

bool AssetFiles::safeName(const std::string& name) {
    if (name.empty() || name.front() == '/' || name.front() == '\\') return false;
    if (name.find(':') != std::string::npos || name.find('\\') != std::string::npos) return false;
    // keine ".."-Teile (kein Ausbruch aus dem Pack-Ordner)
    size_t pos = 0;
    while (pos <= name.size()) {
        size_t slash = name.find('/', pos);
        if (slash == std::string::npos) slash = name.size();
        if (name.compare(pos, slash - pos, "..") == 0) return false;
        pos = slash + 1;
    }
    return true;
}

bool AssetFiles::mount(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    roots_.push_back(dir);
    return true;
}

int AssetFiles::mountPacks(const fs::path& packsDir) {
    std::error_code ec;
    if (!fs::is_directory(packsDir, ec)) return 0;

    std::vector<fs::path> packs;
    for (const auto& entry : fs::directory_iterator(packsDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        const std::string name = entry.path().filename().string();
        if (name.empty() || name[0] == '_' || name[0] == '.') continue;
        packs.push_back(entry.path());
    }
    std::sort(packs.begin(), packs.end());

    int count = 0;
    for (const fs::path& p : packs) {
        if (mount(p)) {
            LOG_INFO("Pack: %s", p.filename().string().c_str());
            ++count;
        }
    }
    return count;
}

bool AssetFiles::resolve(const std::string& name, fs::path& out) const {
    if (!safeName(name)) return false;
    std::error_code ec;
    for (auto it = roots_.rbegin(); it != roots_.rend(); ++it) {
        const fs::path candidate = *it / fs::path(name);
        if (fs::is_regular_file(candidate, ec)) {
            out = candidate;
            return true;
        }
    }
    return false;
}

bool AssetFiles::exists(const std::string& name) const {
    fs::path p;
    return resolve(name, p);
}

bool AssetFiles::readBytes(const std::string& name, std::vector<uint8_t>& out) const {
    fs::path p;
    if (!resolve(name, p)) return false;
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool AssetFiles::readText(const std::string& name, std::string& out) const {
    std::vector<uint8_t> bytes;
    if (!readBytes(name, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    // UTF-8-BOM entfernen (Windows-Editoren)
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF && static_cast<unsigned char>(out[1]) == 0xBB &&
        static_cast<unsigned char>(out[2]) == 0xBF)
        out.erase(0, 3);
    return true;
}

std::vector<std::string> AssetFiles::readTextLayers(const std::string& name) const {
    std::vector<std::string> out;
    if (!safeName(name)) return out;
    std::error_code ec;
    for (const fs::path& root : roots_) {
        const fs::path candidate = root / fs::path(name);
        if (!fs::is_regular_file(candidate, ec)) continue;
        std::ifstream f(candidate, std::ios::binary);
        if (!f) continue;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
            static_cast<unsigned char>(text[2]) == 0xBF)
            text.erase(0, 3);
        out.push_back(std::move(text));
    }
    return out;
}

std::vector<std::string> AssetFiles::list(const std::string& dir, const std::string& extension) const {
    std::set<std::string> found;
    if (!safeName(dir)) return {};
    std::error_code ec;
    for (const fs::path& root : roots_) {
        const fs::path folder = root / fs::path(dir);
        if (!fs::is_directory(folder, ec)) continue;
        for (const auto& entry : fs::directory_iterator(folder, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (!extension.empty() && entry.path().extension().string() != extension) continue;
            found.insert(dir + "/" + entry.path().filename().string());
        }
    }
    return std::vector<std::string>(found.begin(), found.end());
}

bool AssetFiles::findProjectRoot(const fs::path& start, fs::path& out) {
    std::error_code ec;
    fs::path p = fs::absolute(start, ec);
    for (int i = 0; i < 8 && !p.empty(); ++i) {
        if (fs::is_directory(p / "assets" / "base", ec)) {
            out = p;
            return true;
        }
        const fs::path parent = p.parent_path();
        if (parent == p) break;
        p = parent;
    }
    return false;
}
