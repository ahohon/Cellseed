#include "cellseed/elf.hpp"

#include <algorithm>
#include <bit>
#include <new>
#include <utility>
#include <vector>

namespace cellseed {
namespace {
struct Segment {
    std::uint64_t addr, offset, file_n, mem_n;
    std::uint32_t flags;
};
constexpr bool fits(std::uint64_t start, std::uint64_t count, std::uint64_t limit) {
    return start <= limit && count <= limit - start;
}
}
ElfResult load_elf(std::span<const std::uint8_t> data, Memory& memory, ElfOptions opts) {
    const auto fail = [](const char* message) { return ElfResult{.error=message}; };
    // Magic classification is not container validation and grants no access
    // to embedded content. All non-ELF formats still fail before guest state.
    if (data.size() < 4) {
        return fail("truncated executable format signature; guest not started");
    }
    if (data[0] == 'S' && data[1] == 'C' && data[2] == 'E' && data[3] == 0) {
        return fail("SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started");
    }
    if (data[0] != 0x7f || data[1] != 'E' || data[2] != 'L' || data[3] != 'F') {
        return fail("unrecognized executable signature; expected a plaintext ELF file; guest not started");
    }
    if (data.size() < 64) {
        return fail("incomplete or unsupported ELF64 header; guest not started");
    }
    if (data[4] != 2 || data[5] != 2 || data[6] != 1) {
        return fail("expected ELF64 big-endian v1");
    }
    const auto read = [&](std::size_t offset, unsigned n) {
        std::uint64_t v = 0;
        for (unsigned i = 0; i < n; ++i) v = (v << 8) | data[offset + i];
        return v;
    };
    if (read(16, 2) != 2 || read(18, 2) != 21 || read(20, 4) != 1 || read(52, 2) != 64) {
        return fail("expected a PPC64 ET_EXEC ELF header");
    }
    if (opts.cell_thread && (opts.elf_v1_descriptor || data[7]!=0x66 || data[8]!=0))
        return fail("expected compact CELL_LV2 entry profile");
    if(memory.has_sparse_image())return fail("static sparse image already installed");
    if(opts.cell_sparse_image && !opts.cell_thread)return fail("sparse image requires explicit compact CELL_LV2 profile");

    std::optional<CellTls> tls;
    std::uint64_t tls_offset=0,tls_alignment=0;
    bool process_params_seen=false;
    std::optional<CellProcessParameters> process_params;
    std::uint64_t param_va=0,param_off=0,param_bytes=0;
    auto entry = read(24, 8);
    const auto phoff = read(32, 8);
    const auto phsize = read(54, 2);
    const auto phnum = read(56, 2);
    if (phnum == 0 || phnum > 4096 || phsize != 56 || phoff < 64 ||
        !fits(phoff, phsize * phnum, data.size())) {
        return fail("invalid or unsupported program header table");
    }
    std::vector<Segment> segs;
    for (std::uint64_t i = 0; i < phnum; ++i) {
        const auto p = static_cast<std::size_t>(phoff + i * phsize);
        const auto type = read(p, 4);
        if (type == 2 || type == 3) return fail("PT_DYNAMIC/PT_INTERP dynamic linking is not supported");
        if (type == 0x60000001 && opts.cell_thread) {
            // Keep the existing default profile strict. The optional
            // profile recognizes one explicit bounded process record only.
            if(process_params_seen)return fail("unsupported CELL_LV2 primary process parameters");
            process_params_seen=true;
            const auto flags=read(p+4,4),off=read(p+8,8),va=read(p+16,8),pa=read(p+24,8),
                filesz=read(p+32,8),memsz=read(p+40,8),align=read(p+48,8);
            if(!flags&&!off&&!va&&!pa&&!filesz&&!memsz&&(align==1 || (opts.cell_sparse_image&&align==8)))continue;
            const bool legacy=opts.cell_explicit_process_parameters && filesz==40 && memsz==40;
            const bool psl1ght=opts.cell_psl1ght_process_parameters && filesz==32 && memsz==32;
            if((!legacy && !psl1ght) || flags || align!=8 || va!=pa || off%8 || va%8 ||
               !fits(off,filesz,data.size()) || !fits(va,memsz,memory.size()))
                return fail("unsupported CELL_LV2 primary process parameters");
            if(legacy){
                // Preserve the original exact 40-byte record profile,
                // including the zero crash-dump and alignment padding.
                if(read(off,4)!=36 || read(off+4,4)!=0x13bcc5f6u ||
                    read(off+8,4)!=0x00330000u || read(off+12,4)!=0x00400001u ||
                    read(off+16,4)!=1001 || read(off+20,4)!=0x10000u ||
                    read(off+24,4)!=0x100000u || read(off+28,4) || read(off+32,4) || read(off+36,4))
                    return fail("unsupported CELL_LV2 explicit process record");
                process_params=CellProcessParameters{0x00330000u,0x00400001u,1001,0x10000u,0x100000u};
            }else{
                // PSL1GHT public SYS_PROCESS_PARAM uses exact 8 words and
                // default PPC segment. Single unprivileged PPU priority
                // metadata 0..3071; only the existing 64 KiB and 1 MiB
                // stack and 1 MiB malloc-page profiles are implemented.
                const auto prio=read(off+16,4),stack=read(off+20,4);
                if(read(off,4)!=32 || read(off+4,4)!=0x13bcc5f6u ||
                   read(off+8,4)!=0x00009000u || read(off+12,4)!=0x00192001u ||
                   prio>3071 || (stack!=0x10000u && stack!=Memory::stack_bytes) || read(off+24,4)!=0x100000u || read(off+28,4))
                    return fail("unsupported CELL_LV2 PSL1GHT process record");
                process_params=CellProcessParameters{0x00009000u,0x00192001u,static_cast<std::uint32_t>(prio),static_cast<std::uint32_t>(stack),0x100000u};
            }
            param_va=va;param_off=off;param_bytes=filesz;continue;
        }
        if (type == 7 && opts.cell_thread) {
            const auto off=read(p+8,8), va=read(p+16,8), f=read(p+32,8), m=read(p+40,8), al=read(p+48,8);
            if (tls || read(p+4,4)!=4 || !m || m>CellTls::end-CellTls::data || f>m ||
                !fits(off,f,data.size()) || !fits(va,m,memory.size()) || va>UINT32_MAX ||
                (al>1 && (!std::has_single_bit(al) || al>0x1000 || va%al || off%al)))
                return fail("unsupported CELL_LV2 TLS template");
            tls=CellTls{static_cast<std::uint32_t>(va),static_cast<std::uint32_t>(f),static_cast<std::uint32_t>(m)};
            tls_offset=off;tls_alignment=al;
            continue;
        }
        if (type == 7) {
            return ElfResult{.error = "PT_TLS thread-local storage is not supported: phdr=" +
                std::to_string(i) + " filesz=" + std::to_string(read(p + 32, 8)) +
                " memsz=" + std::to_string(read(p + 40, 8))};
        }
        if (type != 1) continue;
        const auto align = read(p + 48, 8);
        const Segment seg{read(p + 16, 8), read(p + 8, 8), read(p + 32, 8), read(p + 40, 8),
                          static_cast<std::uint32_t>(read(p + 4, 4))};
        const bool flat_range=fits(seg.addr,seg.mem_n,memory.size());
        const bool sparse_range=opts.cell_sparse_image && seg.mem_n &&
            seg.addr>=Memory::sparse_image_begin && seg.addr<Memory::sparse_image_end &&
            fits(seg.addr,seg.mem_n,Memory::sparse_image_end) &&
            (seg.flags==0x00400004u || seg.flags==0x00600006u) &&
            seg.addr==read(p+24,8) && align==0x10000u && seg.addr%align==0;
        if (seg.file_n > seg.mem_n || !fits(seg.offset, seg.file_n, data.size()) ||
            (!flat_range && !sparse_range)) {
            return fail("invalid PT_LOAD file or guest memory range");
        }
        // Never allow a larger flat vector to implicitly bypass high
        // image attribute constraints for this explicit sparse profile.
        if(opts.cell_sparse_image && seg.addr>=Memory::sparse_image_begin && !sparse_range)
            return fail("unsupported sparse image load attributes");
        // A published CELL_LV2 linker output carries empty data/rodata records
        // at VA=PA=0 with a real, non-congruent file cursor. No byte exists to
        // map or clear. Keep the exception to the observed profile, *after*
        // range/size validation and before constructing any load/writable span.
        if (data[7] == 0x66 && data[8] == 0 && seg.file_n == 0 && seg.mem_n == 0 &&
            seg.addr == 0 && read(p + 24, 8) == 0 &&
            (seg.flags == 4 || seg.flags == 6 || seg.flags == 0x06600006u) &&
            align == 0x10000) continue;
        if (align > 1 && (!std::has_single_bit(align) || (seg.offset % align != seg.addr % align))) {
            return fail("invalid PT_LOAD alignment");
        }
        if (seg.mem_n != 0) segs.push_back(seg);
    }
    std::sort(segs.begin(), segs.end(), [](const Segment& a, const Segment& b) { return a.addr < b.addr; });
    std::uint64_t sparse_total=0;std::size_t sparse_count=0;
    for(const auto& seg:segs)if(opts.cell_sparse_image && seg.addr>=Memory::sparse_image_begin){
        if(++sparse_count>Memory::sparse_image_region_limit ||
           seg.mem_n>Memory::sparse_image_bytes_limit-sparse_total)
            return fail("sparse image backing exceeds bounded profile");
        sparse_total+=seg.mem_n;
    }
    if(opts.cell_sparse_image && !sparse_count)return fail("sparse image profile requires high data");

    for (std::size_t i = 1; i < segs.size(); ++i) {
        if (segs[i].addr < segs[i - 1].addr + segs[i - 1].mem_n) return fail("overlapping PT_LOAD ranges");
    }
    const auto segment_for = [&](std::uint64_t va, std::uint64_t width, bool exec) -> const Segment* {
        for (const auto& seg : segs) {
            if ((!exec || (seg.flags & 1u)) && va >= seg.addr && fits(va - seg.addr, width, seg.file_n)) {
                return &seg;
            }
        }
        return nullptr;
    };
    if(process_params){
        const auto* seg=segment_for(param_va,param_bytes,false);
        if(!seg || !(seg->flags&4u) || param_off<seg->offset ||
            param_off-seg->offset!=param_va-seg->addr)
            return fail("explicit process record not in readable file-backed PT_LOAD");
    }
    if (opts.cell_thread) {
        if (!tls || memory.size()<CellTls::end) return fail("missing TLS template or unavailable thread region");
        bool mapped=false;
        for (const auto& seg:segs) {
            if (seg.addr<Memory::stack_guard) return fail("PT_LOAD overlaps compact profile null guard");
            if (seg.addr<CellTls::end && seg.addr+seg.mem_n>CellTls::region)
                return fail("PT_LOAD overlaps reserved thread region");
            if ((seg.flags&4u) && tls->va>=seg.addr) {
                const auto d=tls->va-seg.addr;
                if (fits(d,tls->memsz,seg.mem_n) && fits(d,tls->filesz,seg.file_n) &&
                    tls_offset>=seg.offset && tls_offset-seg.offset==d) mapped=true;
                // gABI zero-file TLS initialization image: pure .tbss at
                // the exact end of a readable non-executable low RW load.
                // No initialized template byte exists to map or copy;
                // the independent TLS instance is zeroed on initialization.
                // This boundary does not require an unrelated high sparse
                // static image. Preserve the observed sparse profile and
                // exclude a newly admitted tail that aliases the reserved
                // per-thread instance, even though its source has no bytes.
                const bool outside_instance=tls->va>=CellTls::end ||
                    (tls->va<CellTls::region && tls->memsz<=CellTls::region-tls->va);
                if(!tls->filesz && (seg.flags&3u)==2u &&
                   seg.addr<Memory::sparse_image_begin && d==seg.mem_n &&
                   tls_offset==seg.offset+seg.file_n && seg.mem_n==seg.file_n && outside_instance)
                    mapped=true;
            }
        }
        if (!mapped) return fail("TLS template not inside one readable PT_LOAD");
    }
    std::uint64_t toc = 0, env = 0;
    if (opts.cell_thread) {
        const auto* seg=segment_for(entry,8,false);
        if ((entry&3u) || !seg || !(seg->flags&4u)) return fail("invalid compact CELL_LV2 entry descriptor");
        const auto off=static_cast<std::size_t>(seg->offset+entry-seg->addr);
        entry=read(off,4); toc=read(off+4,4);
        if (!entry || !toc || (toc&3u)) return fail("invalid compact CELL_LV2 entry/TOC");
    } else if (opts.elf_v1_descriptor) {
        const auto* seg = segment_for(entry, 24, false);
        if (entry % 8 != 0 || seg == nullptr) return fail("invalid ELFv1 entry descriptor");
        const auto offset = static_cast<std::size_t>(seg->offset + (entry - seg->addr));
        entry = read(offset, 8);
        toc = read(offset + 8, 8);
        env = read(offset + 16, 8);
    }
    if (entry % 4 != 0 || segment_for(entry, 4, true) == nullptr) {
        return fail("entry is not a file-backed executable instruction");
    }
    std::vector<GuestRange> writable, readable;
    for (const auto& seg : segs) {
        if (seg.flags & 2u) writable.push_back({seg.addr, seg.mem_n});
        if (seg.flags & 4u) readable.push_back({seg.addr, seg.mem_n});
    }
    // Allocate and initialize the entire sparse part privately, before
    // either low or high guest image is modified. No mapped hole or
    // allocation after the image transaction has committed.
    if(opts.cell_sparse_image){
        std::vector<SparseImageRegion> sparse;
        try{
            sparse.reserve(sparse_count);
            for(const auto& seg:segs)if(seg.addr>=Memory::sparse_image_begin){
                SparseImageRegion image{static_cast<std::uint32_t>(seg.addr),bool(seg.flags&2u),
                                         std::vector<std::uint8_t>(static_cast<std::size_t>(seg.mem_n))};
                const auto initial=data.subspan(static_cast<std::size_t>(seg.offset),static_cast<std::size_t>(seg.file_n));
                std::copy(initial.begin(),initial.end(),image.bytes.begin());
                sparse.push_back(std::move(image));
            }
        }catch(const std::bad_alloc&){return fail("unable to allocate bounded sparse image");}
        if(!memory.install_sparse_image(std::move(sparse)))return fail("unable to install bounded sparse image");
    }
    // Do not touch low guest memory until all segments and the entry
    // point validate and every sparse allocation is staged successfully.
    for (const auto& seg : segs) {
        if(opts.cell_sparse_image && seg.addr>=Memory::sparse_image_begin)continue;
        memory.copy(seg.addr, data.subspan(static_cast<std::size_t>(seg.offset), static_cast<std::size_t>(seg.file_n)));
        memory.clear(seg.addr + seg.file_n, seg.mem_n - seg.file_n);
    }
    memory.set_image_writable(std::move(writable));
    memory.set_image_readable(std::move(readable));
    if(opts.cell_sparse_image && tls){
        // Recorded only after complete ELF validation and successful
        // static-image installation, for a separate host pre-entry API.
        memory.sparse_tls_template_=Memory::SparseTlsTemplate{tls->va,tls->filesz,tls->memsz,
            static_cast<std::uint32_t>(tls_alignment)};
    }
    return ElfResult{.entry=entry, .toc=toc, .environment=env, .error={}, .tls=tls, .process_parameters=process_params};
}
} // namespace cellseed

