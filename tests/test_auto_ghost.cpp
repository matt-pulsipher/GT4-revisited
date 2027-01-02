// Automatic ghost storage and policy (save/auto_ghost.*): config parsing, key formatting,
// path construction (including Android SAF URIs), Latest vs Best overwrite rules, and round-trip.

#include "test_framework.h"

#include "gt4r/save/auto_ghost.h"
#include "gt4r/save/host_files.h"

#include <cstring>

using namespace gt4r;
using namespace gt4r::save;

namespace {

Bytes fake_payload(s64 ms, u8 tag) {
    Bytes b(16, tag);
    std::memcpy(b.data(), &ms, sizeof(ms));
    return b;
}

std::optional<s64> read_fake_time(ByteSpan b) {
    if (b.size() < sizeof(s64)) return std::nullopt;
    s64 ms = 0;
    std::memcpy(&ms, b.data(), sizeof(ms));
    return ms > 0 ? std::optional<s64>(ms) : std::nullopt;
}

} // namespace

TEST(auto_ghost_parse_mode) {
    CHECK(parse_auto_ghost("") == AutoGhostMode::Off);
    CHECK(parse_auto_ghost("off") == AutoGhostMode::Off);
    CHECK(parse_auto_ghost("unknown") == AutoGhostMode::Off);
    CHECK(parse_auto_ghost("latest") == AutoGhostMode::Latest);
    CHECK(parse_auto_ghost("LATEST") == AutoGhostMode::Latest);
    CHECK(parse_auto_ghost("Latest") == AutoGhostMode::Latest);
    CHECK(parse_auto_ghost("best") == AutoGhostMode::Best);
    CHECK(parse_auto_ghost("BEST") == AutoGhostMode::Best);
}

TEST(auto_ghost_keys_and_paths) {
    // License keys normalize regional prefixes so menu labels and explicit race labels share one slot.
    CHECK(auto_ghost_key("license", "l0b0001", "testcourse_100m", "demio_glx_99") == "license_l0b0001");
    CHECK(auto_ghost_key("license", "usl0b0001", "testcourse_100m", "demio_glx_99") == "license_l0b0001");
    CHECK(auto_ghost_key("license", "EULIB0008", "newyork", "crossfire_04") == "license_lib0008");
    CHECK(auto_ghost_key("license", "jpl0c0003", "gymkhana_spiral_r", "griffith_500_94") == "license_l0c0003");
    CHECK(auto_ghost_key("license", "", "testcourse_100m", "demio_glx_99").empty());

    // Time trial and free run key by course + car and stay separate from each other.
    CHECK(auto_ghost_key("time_trial", "", "tsukuba", "r34_gtr_vspec2_00") == "time_trial_tsukuba__r34_gtr_vspec2_00");
    CHECK(auto_ghost_key("freerun", "", "tsukuba", "r34_gtr_vspec2_00") == "freerun_tsukuba__r34_gtr_vspec2_00");
    CHECK(auto_ghost_key("time_trial", "", "", "r34_gtr_vspec2_00").empty());
    CHECK(auto_ghost_key("freerun", "", "tsukuba", "").empty());

    // Other sequences do not support auto ghosts.
    CHECK(auto_ghost_key("single_race", "sr0001", "tsukuba", "demio_glx_99").empty());
    CHECK(auto_ghost_key("championship", "ch0001", "tsukuba", "demio_glx_99").empty());
    CHECK(auto_ghost_key("mission", "l0m0001", "tsukuba", "demio_glx_99").empty());

    // Unsafe path characters are sanitized away.
    const std::string safe = auto_ghost_key("license", "../evil/test", "c", "car");
    CHECK(safe.find('/') == std::string::npos);
    CHECK(safe.find("..") == std::string::npos);

    // Path joins cleanly with POSIX paths, trailing slashes, and Android SAF tree URIs.
    CHECK(auto_ghost_path("/tmp/data/", "license_l0b0001") == "/tmp/data/replays/ghosts/license_l0b0001.ghost");
    CHECK(auto_ghost_path("/tmp/data", "license_l0b0001") == "/tmp/data/replays/ghosts/license_l0b0001.ghost");
    CHECK(auto_ghost_path("content://com.android.externalstorage.documents/tree/primary%3AGames/spec-ii", "license_l0b0001") ==
          "content://com.android.externalstorage.documents/tree/primary%3AGames/spec-ii/replays/ghosts/license_l0b0001.ghost");
    CHECK(auto_ghost_path("", "license_l0b0001").empty());
    CHECK(auto_ghost_path("/tmp/data", "").empty());
}

TEST(auto_ghost_save_and_load_modes) {
    const std::string dir = test::fresh_dir("gt4r_auto_ghost");
    const std::string key = auto_ghost_key("license", "l0b0001", "testcourse_100m", "demio_glx_99");
    CHECK(!load_auto_ghost(dir, key).has_value());

    // Off writes nothing.
    const Bytes run1 = fake_payload(10'500, 0x11);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Off, run1, 10'500, read_fake_time) == AutoGhostResult::Failed);
    CHECK(!load_auto_ghost(dir, key).has_value());

    // Invalid inputs write nothing.
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Latest, {}, 10'500, read_fake_time) == AutoGhostResult::Failed);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Latest, run1, 0, read_fake_time) == AutoGhostResult::Failed);

    // Latest writes the first run and always overwrites, even with a slower run.
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Latest, run1, 10'500, read_fake_time) == AutoGhostResult::Written);
    CHECK(load_auto_ghost(dir, key) == run1);

    const Bytes run2_slower = fake_payload(11'800, 0x22);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Latest, run2_slower, 11'800, read_fake_time) == AutoGhostResult::Written);
    CHECK(load_auto_ghost(dir, key) == run2_slower);

    // Best keeps an existing faster or equal ghost, and replaces only when strictly faster.
    const Bytes run3_slower = fake_payload(12'400, 0x33);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Best, run3_slower, 12'400, read_fake_time) == AutoGhostResult::Kept);
    CHECK(load_auto_ghost(dir, key) == run2_slower);

    const Bytes run4_equal = fake_payload(11'800, 0x44);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Best, run4_equal, 11'800, read_fake_time) == AutoGhostResult::Kept);
    CHECK(load_auto_ghost(dir, key) == run2_slower);

    const Bytes run5_faster = fake_payload(9'900, 0x55);
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Best, run5_faster, 9'900, read_fake_time) == AutoGhostResult::Written);
    CHECK(load_auto_ghost(dir, key) == run5_faster);

    // Best overwrites a corrupt or unreadable existing file.
    const std::string path = auto_ghost_path(dir, key);
    CHECK(host::write(path, Bytes{0x01, 0x02}));
    CHECK(save_auto_ghost(dir, key, AutoGhostMode::Best, run2_slower, 11'800, read_fake_time) == AutoGhostResult::Written);
    CHECK(load_auto_ghost(dir, key) == run2_slower);
}
