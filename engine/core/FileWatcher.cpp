#include "core/FileWatcher.h"

#include <chrono>

namespace fs = std::filesystem;

uint64_t FileWatcher::snapshot() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    std::error_code ec;
    for (const fs::path& dir : dirs_) {
        if (!fs::is_directory(dir, ec)) continue;
        // Reihenfolge der Verzeichnisiteration ist unbestimmt -> Beitraege per Summe verknuepfen (kommutativ)
        uint64_t sum = 0;
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;
            uint64_t fh = 1469598103934665603ull;
            for (unsigned char c : it->path().generic_string()) fh = (fh ^ c) * 1099511628211ull;
            const auto t = fs::last_write_time(it->path(), e2);
            const uint64_t size = fs::file_size(it->path(), e2);
            fh = (fh ^ static_cast<uint64_t>(t.time_since_epoch().count())) * 1099511628211ull;
            fh = (fh ^ size) * 1099511628211ull;
            sum += fh;
        }
        mix(sum);
    }
    return h;
}

bool FileWatcher::poll() {
    const uint64_t now = snapshot();
    if (!primed_) {
        primed_ = true;
        last_ = now;
        return false;
    }
    const bool changed = now != last_;
    last_ = now;
    return changed;
}

void FileWatcher::sync() {
    last_ = snapshot();
    primed_ = true;
}
