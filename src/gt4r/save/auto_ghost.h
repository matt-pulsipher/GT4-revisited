#pragma once

// Automatic ghost persistence (Settings > Views & replays > Auto ghost): keeps one ghost
// per license test or course + car in `<data_dir>/replays/ghosts/<key>.ghost`, separate from
// `memorycard/` so PS2 memory card exports stay untouched and Android SAF lookups stay O(1).

#include "gt4r/base/types.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace gt4r::save {

enum class AutoGhostMode { Off, Latest, Best };

// Parses `[replays] auto_ghost` ("latest", "best"; anything else is Off).
AutoGhostMode parse_auto_ghost(std::string_view value);

// Deterministic key for an event's auto ghost (without directory or extension), or empty when
// the sequence does not support auto ghosts or lacks the needed identifiers.
std::string auto_ghost_key(std::string_view sequence, std::string_view race, std::string_view course, std::string_view car);

// Full path `<data_dir>/replays/ghosts/<key>.ghost`, or empty when `data_dir` or `key` is empty.
std::string auto_ghost_path(const std::string& data_dir, const std::string& key);

// Reads the saved auto ghost bytes, or nullopt when missing or unreadable.
std::optional<Bytes> load_auto_ghost(const std::string& data_dir, const std::string& key);

// Extracts the lap time (ms) from an existing auto ghost payload for Best-mode comparison.
using AutoGhostTimeFn = std::function<std::optional<s64>(ByteSpan)>;

// Writes `data` (encoded GhostData / Demonstration bytes for `time_ms`) according to `mode`.
// In Best mode, keeps any existing ghost whose parsed time is <= `time_ms`.
enum class AutoGhostResult { Written, Kept, Failed };
AutoGhostResult save_auto_ghost(const std::string& data_dir, const std::string& key, AutoGhostMode mode, ByteSpan data, s64 time_ms,
                                const AutoGhostTimeFn& existing_time);

} // namespace gt4r::save
