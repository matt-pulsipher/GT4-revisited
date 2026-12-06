#include "gt4r/disc/program_image.h"

#include <algorithm>
#include <limits>
#include <vector>

namespace gt4r {

namespace {

constexpr u16 kElfTypeExec = 2;
constexpr u16 kElfMachineMips = 8;
constexpr u32 kElfPtLoad = 1;
constexpr u32 kElfPhdrSize = 32;
constexpr u32 kMaxPhdrs = 256;
constexpr u32 kMaxImageBytes = 0x02000000; // 32 MB, matching CoreImage::decode

gt3r::CoreImage decode_elf(ByteSpan file) {
    if (file.size() < 52 || !is_elf_program(file)) throw FormatError("ELF program: bad header");
    if (file[4] != 1 || file[5] != 1 || file[6] != 1) throw FormatError("ELF program: not 32-bit little-endian");
    if (rd16(file, 16) != kElfTypeExec || rd16(file, 18) != kElfMachineMips || rd32(file, 20) != 1)
        throw FormatError("ELF program: not a MIPS executable");

    const u32 entry = rd32(file, 24);
    const u32 phoff = rd32(file, 28);
    const u16 phentsize = rd16(file, 42);
    const u16 phnum = rd16(file, 44);
    if (phnum == 0 || phnum > kMaxPhdrs || phentsize < kElfPhdrSize || u64(phoff) + u64(phnum) * phentsize > file.size())
        throw FormatError("ELF program: program headers out of range");

    struct Segment {
        u32 addr;
        u32 offset;
        u32 size;
    };
    std::vector<Segment> segs;
    u64 lo = ~u64(0), hi = 0;
    for (u16 i = 0; i < phnum; ++i) {
        const size_t at = size_t(phoff) + size_t(i) * phentsize;
        if (rd32(file, at) != kElfPtLoad) continue;
        const u32 offset = rd32(file, at + 4);
        const u32 vaddr = rd32(file, at + 8);
        const u32 paddr = rd32(file, at + 12);
        const u32 filesz = rd32(file, at + 16);
        if (filesz == 0) continue;
        if (offset > file.size() || file.size() - offset < filesz) throw FormatError("ELF program: segment past the end");
        const u32 target = paddr ? paddr : vaddr;
        segs.push_back({target, offset, filesz});
        lo = std::min<u64>(lo, target);
        hi = std::max<u64>(hi, u64(target) + filesz);
    }
    if (segs.empty() || hi <= lo || hi - lo > kMaxImageBytes || hi > std::numeric_limits<u32>::max())
        throw FormatError("ELF program: segments out of range");

    gt3r::CoreImage img;
    img.entry_point = entry;
    img.load_address = u32(lo);
    img.image_size = u32(hi - lo);
    img.program.assign(img.image_size, 0);
    for (const Segment& s : segs)
        std::copy_n(file.begin() + s.offset, s.size, img.program.begin() + (s.addr - img.load_address));
    if (img.entry_point < img.load_address || u64(img.entry_point) >= u64(img.load_address) + img.image_size)
        throw FormatError("ELF program: entry point outside the image");
    return img;
}

} // namespace

bool is_elf_program(ByteSpan file) {
    return file.size() >= 4 && file[0] == 0x7F && file[1] == 'E' && file[2] == 'L' && file[3] == 'F';
}

gt3r::CoreImage decode_program(ByteSpan file) {
    return is_elf_program(file) ? decode_elf(file) : gt3r::CoreImage::decode(file);
}

} // namespace gt4r
