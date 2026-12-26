#pragma once

#include <cstdint>
#include <string>

namespace gt4r::memory {

// Process working set in bytes, or zero if the OS doesn't expose it. Also used by --stats and the sweep.
std::uint64_t resident_bytes();

// A snapshot for the game log. GPU allocations can share physical memory with the process, so never add the two.
std::string usage();

} // namespace gt4r::memory
