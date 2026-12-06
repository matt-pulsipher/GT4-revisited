#pragma once

// The disc's game program unpacked into memory: either a packed CORE.GT4 container (retail Gran
// Turismo 4 and Prologue) or an uncompressed 32-bit little-endian MIPS ELF (the Online Public Beta
// and builds derived from it, whose BOOT2 ELF is the program itself).

#include "disc/core_image.h"
#include "gt4r/base/types.h"

namespace gt4r {

bool is_elf_program(ByteSpan file);

// Decodes a CORE.GT4 container or a MIPS32 ELF into a flat CoreImage. Throws FormatError.
gt3r::CoreImage decode_program(ByteSpan file);

} // namespace gt4r
