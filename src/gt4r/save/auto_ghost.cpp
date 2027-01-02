#include "gt4r/save/auto_ghost.h"

#include "gt4r/save/host_files.h"

#include <cctype>

namespace gt4r::save {

namespace {

std::string lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(char(std::tolower(c)));
    return out;
}

std::string sanitize_token(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '_' || c == '-') out.push_back(char(std::tolower(c)));
        else out.push_back('-');
    }
    return out;
}

std::string normalize_license_code(std::string_view race) {
    std::string s = sanitize_token(race);
    if (s.size() == 9 && s[2] == 'l') {
        const std::string_view prefix(s.data(), 2);
        if (prefix == "us" || prefix == "eu" || prefix == "jp" || prefix == "kr" || prefix == "tw" || prefix == "cn" || prefix == "ch")
            s.erase(0, 2);
    }
    return s;
}

std::string strip_trailing_slash(std::string s) {
    while (s.size() > 1 && (s.back() == '/' || s.back() == '\\')) s.pop_back();
    return s;
}

} // namespace

AutoGhostMode parse_auto_ghost(std::string_view value) {
    const std::string v = lower_ascii(value);
    if (v == "latest") return AutoGhostMode::Latest;
    if (v == "best") return AutoGhostMode::Best;
    return AutoGhostMode::Off;
}

std::string auto_ghost_key(std::string_view sequence, std::string_view race, std::string_view course, std::string_view car) {
    if (sequence == "license") {
        if (race.empty()) return {};
        return "license_" + normalize_license_code(race);
    }
    if (sequence == "time_trial" || sequence == "freerun") {
        if (course.empty() || car.empty()) return {};
        return std::string(sequence) + "_" + sanitize_token(course) + "__" + sanitize_token(car);
    }
    return {};
}

std::string auto_ghost_path(const std::string& data_dir, const std::string& key) {
    if (data_dir.empty() || key.empty()) return {};
    return strip_trailing_slash(data_dir) + "/replays/ghosts/" + key + ".ghost";
}

std::optional<Bytes> load_auto_ghost(const std::string& data_dir, const std::string& key) {
    const std::string path = auto_ghost_path(data_dir, key);
    if (path.empty()) return std::nullopt;
    return host::read(path);
}

AutoGhostResult save_auto_ghost(const std::string& data_dir, const std::string& key, AutoGhostMode mode, ByteSpan data, s64 time_ms,
                                const AutoGhostTimeFn& existing_time) {
    if (mode == AutoGhostMode::Off || data_dir.empty() || key.empty() || data.empty() || time_ms <= 0) return AutoGhostResult::Failed;
    const std::string dir = strip_trailing_slash(data_dir) + "/replays/ghosts";
    const std::string path = dir + "/" + key + ".ghost";
    if (mode == AutoGhostMode::Best) {
        if (!existing_time) return AutoGhostResult::Failed;
        if (const std::optional<Bytes> prev = host::read(path)) {
            if (const std::optional<s64> prev_ms = existing_time(*prev); prev_ms && *prev_ms > 0 && time_ms >= *prev_ms) return AutoGhostResult::Kept;
        }
    }
    if (!host::make_dirs(dir)) return AutoGhostResult::Failed;
    return host::write_safely(path, data) ? AutoGhostResult::Written : AutoGhostResult::Failed;
}

} // namespace gt4r::save
