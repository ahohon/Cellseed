#include "cellseed/spu_elf.hpp"

#include <algorithm>
#include <bit>
#include <vector>

namespace cellseed {
namespace {
constexpr unsigned ehsize = 52, phentsize = 32, shentsize = 40, max_headers = 4096;
constexpr bool fits(std::uint64_t off, std::uint64_t count, std::uint64_t limit) {
    return off <= limit && count <= limit - off;
}
struct Segment {
    unsigned index;
    std::uint32_t offset, addr, file_size, mem_size, flags;
};
}

std::string_view name(SpuElfStatus status) {
    switch (status) {
    case SpuElfStatus::ok: return "ok";
    case SpuElfStatus::not_elf: return "expected plaintext ELF32 magic and complete header";
    case SpuElfStatus::wrong_ident: return "expected big-endian ELF32 version 1";
    case SpuElfStatus::wrong_abi: return "expected OSABI NONE, ABI version 0 and zero SPU flags";
    case SpuElfStatus::wrong_machine_or_type: return "expected static SPU ET_EXEC";
    case SpuElfStatus::bad_program_table: return "invalid or unsupported program header table";
    case SpuElfStatus::bad_section_table: return "invalid or unsupported section header table";
    case SpuElfStatus::unsupported_section: return "unsupported section type or attributes";
    case SpuElfStatus::unsupported_program_header: return "unsupported program header or flags";
    case SpuElfStatus::bad_file_range: return "invalid PT_LOAD file range";
    case SpuElfStatus::bad_local_range: return "PT_LOAD does not fit in SPU local store";
    case SpuElfStatus::bad_alignment: return "PT_LOAD alignment or size violates the supported SPU profile";
    case SpuElfStatus::overlapping_segments: return "overlapping PT_LOAD local-store ranges";
    case SpuElfStatus::bad_entry: return "entry is not a file-backed executable instruction";
    }
    return "unknown";
}

SpuElfResult load_spu_elf(std::span<const std::uint8_t> file, Memory& local, SpuElfNoteProfile profile) {
    using S = SpuElfStatus;
    if (file.size() < ehsize || file[0] != 0x7f || file[1] != 'E' || file[2] != 'L' || file[3] != 'F') {
        return {S::not_elf};
    }
    if (file[4] != 1 || file[5] != 2 || file[6] != 1) return {S::wrong_ident};
    // All reads use constants inside the validated ELF, PH, or SH header ranges.
    const auto be = [&](std::size_t offset, unsigned n) {
        std::uint32_t value = 0;
        for (unsigned i = 0; i != n; ++i) value = (value << 8) | file[offset + i];
        return value;
    };
    if (file[7] != 0 || file[8] != 0 || be(36, 4) != 0) return {S::wrong_abi};
    if (be(16, 2) != 2 || be(18, 2) != 23 || be(20, 4) != 1 || be(40, 2) != ehsize) {
        return {S::wrong_machine_or_type};
    }
    const auto entry = be(24, 4);
    const auto phoff = be(28, 4);
    const auto phnum = be(44, 2);
    if (be(42, 2) != phentsize || phoff < ehsize || phnum == 0 || phnum > max_headers ||
        !fits(phoff, std::uint64_t{phnum} * phentsize, file.size())) return {S::bad_program_table};

    const auto shoff = be(32, 4);
    const auto shsize = be(46, 2);
    const auto shnum = be(48, 2);
    const auto shstrndx = be(50, 2);
    // GNU spu-ld emits a non-allocated name record even for static executables.
    // Accept its single known, bounded representation; never interpret its descriptor as a path.
    struct NameNote { unsigned index; std::uint32_t off, size; bool legacy; };
    std::optional<NameNote> section_note;
    const auto valid_name = [&](std::size_t off, std::uint32_t size, bool& legacy) {
        if (size < 24 || !fits(off, size, file.size())) return false;
        const auto n = be(off + 4, 4);
        if (be(off, 4) != 8 || be(off + 8, 4) != 1 || n < 2 || n > 4096 ||
            size != 20 + ((n + 3u) & ~3u)) return false;
        constexpr char owner[] = "SPUNAME"; // including its terminating zero
        for (unsigned k = 0; k < sizeof(owner); ++k) {
            if (file[off + 12 + k] != static_cast<std::uint8_t>(owner[k])) return false;
        }
        // Observed historical variant: exact fixed 32 printable ASCII bytes,
        // no NUL, no path semantics, only in explicitly selected legacy profile.
        if (profile == SpuElfNoteProfile::legacy_fixed32 && n == 32 && size == 52 &&
            std::all_of(file.subspan(off + 20, n).begin(), file.subspan(off + 20, n).end(),
                        [](std::uint8_t b) { return b >= 0x20 && b <= 0x7e; })) {
            legacy = true;
            return true;
        }
        // GNU emits an unrounded descriptor size with its terminating NUL
        // at the last declared byte. SPU ABI 1.9 sec.4.1.2 also specifies
        // the rounded descriptor size: a nonempty terminated name with up
        // to three zero padding bytes inside descsz. Treat either as opaque
        // metadata, never as a path or a request to find another file.
        const auto desc = file.subspan(off + 20, n);
        const auto first_zero = std::find(desc.begin(), desc.end(), std::uint8_t{0});
        if (first_zero == desc.begin() || first_zero == desc.end()) return false;
        const auto name_bytes = static_cast<std::size_t>(first_zero - desc.begin()) + 1u;
        if (name_bytes != n && ((n & 3u) != 0 || n - name_bytes > 3u)) return false;
        // Both in-descriptor and outer alignment padding must remain zero.
        const auto tail = file.subspan(off + 20 + name_bytes, size - 20 - name_bytes);
        return std::all_of(tail.begin(), tail.end(), [](std::uint8_t b) { return b == 0; });
    };
    if (shnum == 0) {
        if (shoff != 0 || shstrndx != 0 || (shsize != 0 && shsize != shentsize)) return {S::bad_section_table};
    } else {
        if (shoff < ehsize || shsize != shentsize || shnum > max_headers || shstrndx >= shnum ||
            !fits(shoff, std::uint64_t{shnum} * shentsize, file.size())) return {S::bad_section_table};
        for (unsigned i = 0; i != shnum; ++i) {
            const auto offset = static_cast<std::size_t>(shoff) + i * shentsize;
            const auto type = be(offset + 4, 4);
            const auto flags = be(offset + 8, 4);
            if (type == 7) { // SHT_NOTE: require an exact matching, non-loadable PT_NOTE below
                const auto off = be(offset + 16, 4), size = be(offset + 20, 4);
                bool legacy = false;
                if (section_note || flags != 0 || be(offset + 12, 4) != 0 ||
                    be(offset + 24, 4) != 0 || be(offset + 28, 4) != 0 || be(offset + 36, 4) != 0 ||
                    be(offset + 32, 4) != 16 || (off & 15u) || !valid_name(off, size, legacy))
                    return {S::unsupported_section, 0, i};
                if (legacy) {
                    const auto overlap = [&](std::uint64_t begin, std::uint64_t length) {
                        return off < begin + length && begin < std::uint64_t{off} + size;
                    };
                    if (overlap(0, ehsize) || overlap(phoff, std::uint64_t{phnum} * phentsize) ||
                        overlap(shoff, std::uint64_t{shnum} * shentsize))
                        return {S::unsupported_section, 0, i};
                }
                section_note = NameNote{i, off, size, legacy};
                continue;
            }
            // Section metadata is never loaded; other special types remain unsupported.
            if (type != 0 && type != 1 && type != 2 && type != 3 && type != 8) return {S::unsupported_section, 0, i};
            if (flags & ((1u << 10) | (1u << 11))) return {S::unsupported_section, 0, i}; // TLS/compression
            if (type != 0 && type != 8 && !fits(be(offset + 16, 4), be(offset + 20, 4), file.size())) {
                return {S::bad_section_table, 0, i};
            }
        }
        if (shstrndx != 0 && be(static_cast<std::size_t>(shoff) + shstrndx * shentsize + 4, 4) != 3) {
            return {S::bad_section_table};
        }
    }

    bool saw_program_note = false;
    std::vector<Segment> segs;
    for (unsigned i = 0; i != phnum; ++i) {
        const auto p = static_cast<std::size_t>(phoff) + i * phentsize;
        const auto type = be(p, 4);
        if (type == 0) continue;
        const auto flags = be(p + 24, 4);
        if (type == 4) { // PT_NOTE, not a local-store segment
            if (saw_program_note || !section_note || section_note->off != be(p + 4, 4) ||
                section_note->size != be(p + 16, 4) || be(p + 8, 4) || be(p + 12, 4) ||
                be(p + 20, 4) != (section_note->legacy ? section_note->size : 0u) || flags != 4 || be(p + 28, 4) != 16)
                return {S::unsupported_program_header, 0, i};
            saw_program_note = true;
            continue;
        }
        if (type != 1 || (flags & ~7u) != 0) return {S::unsupported_program_header, 0, i};
        const Segment seg{i, be(p + 4, 4), be(p + 8, 4), be(p + 16, 4), be(p + 20, 4), flags};
        const auto align = be(p + 28, 4);
        if (seg.file_size > seg.mem_size || !fits(seg.offset, seg.file_size, file.size())) {
            return {S::bad_file_range, 0, i};
        }
        if (!fits(seg.addr, seg.mem_size, Spu::local_size) || !local.covers(seg.addr, seg.mem_size)) {
            return {S::bad_local_range, 0, i};
        }
        if ((seg.addr | seg.offset | seg.file_size | seg.mem_size) & 15u) return {S::bad_alignment, 0, i};
        if (align > 1 && (!std::has_single_bit(align) || seg.offset % align != seg.addr % align)) {
            return {S::bad_alignment, 0, i};
        }
        if (seg.mem_size != 0) segs.push_back(seg);
    }
    if (section_note) {
        if (!saw_program_note) return {S::unsupported_section, 0, section_note->index};
        const auto note_end = std::uint64_t{section_note->off} + section_note->size;
        for (const auto& seg : segs) {
            if (seg.file_size && seg.offset < note_end &&
                section_note->off < std::uint64_t{seg.offset} + seg.file_size)
                return {S::unsupported_program_header, 0, seg.index};
        }
    }
    std::sort(segs.begin(), segs.end(), [](const Segment& a, const Segment& b) { return a.addr < b.addr; });
    for (std::size_t i = 1; i < segs.size(); ++i) {
        if (segs[i].addr < segs[i - 1].addr + segs[i - 1].mem_size) {
            return {S::overlapping_segments, 0, segs[i].index};
        }
    }
    const bool executable = std::any_of(segs.begin(), segs.end(), [&](const Segment& seg) {
        return (seg.flags & 1u) != 0 && entry >= seg.addr && fits(entry - seg.addr, 4, seg.file_size);
    });
    if ((entry & 3u) != 0 || !executable) return {S::bad_entry};
    for (const auto& seg : segs) {
        local.copy(seg.addr, file.subspan(seg.offset, seg.file_size));
        local.clear(seg.addr + seg.file_size, seg.mem_size - seg.file_size);
    }
    return {S::ok, entry};
}
} // namespace cellseed

