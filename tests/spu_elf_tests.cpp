#include "cellseed/spu_elf.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace cellseed;
namespace {
using S = SpuElfStatus;
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)

void put(std::vector<std::uint8_t>& b, unsigned p, unsigned n, std::uint32_t val) {
    while (n > 0) {
        b.at(p + --n) = static_cast<std::uint8_t>(val);
        val >>= 8;
    }
}
constexpr unsigned code_ph = 52, data_ph = 84;
std::vector<std::uint8_t> image() {
    std::vector<std::uint8_t> b(0x100);
    b[0] = 0x7f; b[1] = 'E'; b[2] = 'L'; b[3] = 'F';
    b[4] = 1; b[5] = 2; b[6] = 1;
    put(b, 16, 2, 2); put(b, 18, 2, 23); put(b, 20, 4, 1);
    put(b, 24, 4, 0x104); put(b, 28, 4, 52);
    put(b, 40, 2, 52); put(b, 42, 2, 32); put(b, 44, 2, 2);

    put(b, code_ph, 4, 1); put(b, code_ph + 4, 4, 0x90); put(b, code_ph + 8, 4, 0x100);
    put(b, code_ph + 16, 4, 0x10); put(b, code_ph + 20, 4, 0x10);
    put(b, code_ph + 24, 4, 5); put(b, code_ph + 28, 4, 16);

    put(b, data_ph, 4, 1); put(b, data_ph + 4, 4, 0xb0); put(b, data_ph + 8, 4, 0x180);
    put(b, data_ph + 16, 4, 0x10); put(b, data_ph + 20, 4, 0x20);
    put(b, data_ph + 24, 4, 6); put(b, data_ph + 28, 4, 16);

    put(b, 0x90, 4, 0x6b814203u); // unsupported DFMA marker before e_entry
    put(b, 0x94, 4, 0x4080'0383u); // il $3,7
    put(b, 0x98, 4, 0x2123u); // stop
    put(b, 0xb0, 4, 0x0102'0304u);
    return b;
}

void load_program_data_and_zero_bss() {
    auto elf = image();
    Spu spu;
    spu.local.write(0x17f, 1, 0x45);
    spu.local.write(0x19f, 1, 0x56);
    spu.local.write(0x1a0, 1, 0x67);
    auto r = load_spu_elf(elf, spu.local);
    REQUIRE(r && r.entry == 0x104 && spu.pc == 0);
    REQUIRE(spu.local.read(0x180, 4) == 0x0102'0304u);
    REQUIRE(spu.local.read(0x17f, 1) == 0x45 && spu.local.read(0x19f, 1) == 0 && spu.local.read(0x1a0, 1) == 0x67);
    spu.pc = r.entry;
    const auto stop = spu.run(8);
    REQUIRE(stop.reason == Stop::signal && stop.retired == 2 && stop.pc == 0x108 && stop.detail == 0x2123);
    REQUIRE((spu.gpr[3] == Spu::Quad{7, 7, 7, 7}));
}

void reject_nonprofile_headers() {
    Memory local(Spu::local_size);
    const auto invalid = [&](unsigned p, unsigned n, std::uint32_t value, S expected) {
        auto b = image();
        put(b, p, n, value);
        REQUIRE(load_spu_elf(b, local).status == expected);
    };
    invalid(4, 1, 2, S::wrong_ident);
    invalid(5, 1, 1, S::wrong_ident);
    invalid(7, 1, 3, S::wrong_abi);
    invalid(8, 1, 1, S::wrong_abi);
    invalid(36, 4, 1, S::wrong_abi);
    invalid(16, 2, 3, S::wrong_machine_or_type);
    invalid(18, 2, 21, S::wrong_machine_or_type);
    invalid(40, 2, 51, S::wrong_machine_or_type);
    invalid(28, 4, 0xfffffff0u, S::bad_program_table);
    invalid(44, 2, 0xffffu, S::bad_program_table);
    invalid(44, 2, 0, S::bad_program_table);
    for (auto type : {2u, 3u, 4u, 7u}) invalid(data_ph, 4, type, S::unsupported_program_header);
    invalid(data_ph + 24, 4, 0x10000u, S::unsupported_program_header);
}

void reject_tail_before_mutating_earlier_segment() {
    auto b = image();
    Memory local(Spu::local_size);
    local.write(0x100, 4, 0x55);
    local.write(0x180, 4, 0x66);
    local.write(0x190, 4, 0x77);
    const auto unchanged = [&] {
        REQUIRE(local.read(0x100, 4) == 0x55 && local.read(0x180, 4) == 0x66 && local.read(0x190, 4) == 0x77);
    };
    for (unsigned n = 0; n < 0xc0; ++n) {
        REQUIRE(!load_spu_elf(std::span(b).first(n), local));
        unchanged();
    }
    const auto invalid = [&](unsigned p, std::uint32_t value, S expected) {
        auto modified = b;
        put(modified, p, 4, value);
        const auto r = load_spu_elf(modified, local);
        REQUIRE(r.status == expected && r.index && *r.index == 1);
        unchanged();
    };
    invalid(data_ph + 4, 0xfffffff0u, S::bad_file_range);
    invalid(data_ph + 16, 0x30, S::bad_file_range);
    invalid(data_ph + 8, Spu::local_size - 16, S::bad_local_range);
    invalid(data_ph + 8, 0xfffffff0u, S::bad_local_range);
    invalid(data_ph + 8, 0x100, S::overlapping_segments);
    invalid(data_ph + 8, 0x188, S::bad_alignment);
    invalid(data_ph + 28, 12, S::bad_alignment);
    invalid(data_ph + 28, 32, S::bad_alignment);
    invalid(data_ph + 20, 31, S::bad_alignment);
}

void rejects_entry_outside_full_word_of_executable_file_bytes() {
    Memory local(Spu::local_size);
    const auto bad = [&](std::uint32_t entry) {
        auto b = image();
        put(b, 24, 4, entry);
        REQUIRE(load_spu_elf(b, local).status == S::bad_entry);
    };
    bad(0x102); // misaligned
    bad(0x110); // one-past executable segment
    bad(0x180); // read/write non-executable
    auto b = image();
    put(b, data_ph + 24, 4, 7);
    put(b, 24, 4, 0x190); // executable segment, but entry is in its BSS
    REQUIRE(load_spu_elf(b, local).status == S::bad_entry);
}

void section_table_is_optional_and_only_static_metadata_is_allowed() {
    Memory local(Spu::local_size);
    auto b = image();
    constexpr unsigned shoff = 0x100, s1 = shoff + 40;
    b.resize(shoff + 80);
    put(b, 32, 4, shoff); put(b, 46, 2, 40); put(b, 48, 2, 2); put(b, 50, 2, 1);
    put(b, s1 + 4, 4, 3);  // SHT_STRTAB
    put(b, s1 + 16, 4, 0xc0); put(b, s1 + 20, 4, 1);
    REQUIRE(load_spu_elf(b, local));
    put(b, s1 + 4, 4, 7); // Not a valid SPUNAME note
    REQUIRE(load_spu_elf(b, local).status == S::unsupported_section);
    put(b, s1 + 4, 4, 3);
    put(b, s1 + 20, 4, 0xffff'ffffu);
    REQUIRE(load_spu_elf(b, local).status == S::bad_section_table);
    put(b, 48, 2, 0); // unsupported extended section numbering
    REQUIRE(load_spu_elf(b, local).status == S::bad_section_table);
}

void canonical_name_note_profile() {
    // Independently authored static SPU ELF with a standard-rounded SPUNAME
    // descriptor length, and no bytes interpreted as a filesystem path.
    constexpr unsigned note=0x100;
    auto specimen=[](unsigned chars,unsigned extra=0) {
        const unsigned n=((chars+1u+3u)&~3u)+extra, len=20u+n;
        const unsigned sh=(note+len+15u)&~15u, ns=sh+40u;
        auto b=image();b.resize(sh+80u);
        put(b,32,4,sh);put(b,46,2,40);put(b,48,2,2);
        put(b,data_ph,4,4);put(b,data_ph+4,4,note);put(b,data_ph+8,4,0);
        put(b,data_ph+16,4,len);put(b,data_ph+20,4,0);put(b,data_ph+24,4,4);put(b,data_ph+28,4,16);
        put(b,ns+4,4,7);put(b,ns+16,4,note);put(b,ns+20,4,len);put(b,ns+32,4,16);
        put(b,note,4,8);put(b,note+4,4,n);put(b,note+8,4,1);
        constexpr char owner[]="SPUNAME";
        for(unsigned j=0;j<sizeof(owner);++j)b[note+12+j]=owner[j];
        for(unsigned j=0;j<chars;++j)b[note+20+j]=static_cast<std::uint8_t>('A'+j%26u);
        return b;
    };
    Memory pristine(Spu::local_size);
    for(unsigned i=0;i<Spu::local_size;i+=4)pristine.write(i,4,0x243d0000u+i);
    std::size_t positive=0,negative=0;
    for(auto profile:{SpuElfNoteProfile::strict,SpuElfNoteProfile::legacy_fixed32}){
        auto accept=[&](unsigned chars){
            const auto b=specimen(chars);auto expected=pristine;
            expected.copy(0x100,std::span(b).subspan(0x90,0x10));
            Spu sp;sp.local=pristine;const auto regs=sp.gpr;
            auto r=load_spu_elf(b,sp.local,profile);
            REQUIRE(r&&r.entry==0x104&&sp.pc==0&&sp.gpr==regs&&sp.local.flat_bytes_equal(expected));
            sp.pc=r.entry;auto stop=sp.run(8);
            REQUIRE(stop.reason==Stop::signal&&stop.retired==2&&stop.pc==0x108&&stop.detail==0x2123);
            REQUIRE((sp.gpr[3]==Spu::Quad{7,7,7,7}));
            ++positive;
        };
        for(unsigned n=1;n<=16;++n)accept(n);
        for(unsigned n=4092;n<=4095;++n)accept(n);
        auto reject=[&](const std::vector<std::uint8_t>& b,S status=S::unsupported_section){
            auto mem=pristine;auto r=load_spu_elf(b,mem,profile);
            REQUIRE(r.status==status&&r.index&&*r.index==1&&mem.flat_bytes_equal(pristine));
            ++negative;
        };
        // Every padding position across the three nonzero canonical pad lengths.
        for(unsigned chars=1;chars<=4;++chars){
            const unsigned n=(chars+4u)&~3u;
            for(unsigned pos=chars+1;pos<n;++pos){
                auto b=specimen(chars);b[note+20+pos]=1;reject(b);
            }
        }
        auto empty=specimen(5);empty[note+20]=0;reject(empty);
        auto missing=specimen(5);std::fill_n(missing.begin()+note+20,8,std::uint8_t{'X'});reject(missing);
        auto partial=specimen(5);put(partial,note+4,4,7);reject(partial); // unrounded length, interior NUL
        reject(specimen(5,4)); // more than canonical alignment padding
        auto ph_mismatch=specimen(5);put(ph_mismatch,data_ph+16,4,27);reject(ph_mismatch,S::unsupported_program_header);
        auto overlap=specimen(5);put(overlap,code_ph+4,4,note);auto mem=pristine;
        REQUIRE(load_spu_elf(overlap,mem,profile).status==S::unsupported_program_header&&mem.flat_bytes_equal(pristine));
        ++negative;
    }
    std::cout<<"SPU canonical SPUNAME descriptor: "<<positive<<" accepted, "<<negative<<" refused; complete 256KiB LS comparisons, actual STOP and unchanged metadata\n";
}

void gnu_name_note_profile() {
    canonical_name_note_profile();
    // All bytes are original fixture data. Replace the old data PH with a GNU-style
    // nonloadable metadata PH and add a corresponding nonallocated note section.
    constexpr unsigned note=0x100, sh=0x140, ns=sh+40, len=28;
    auto b=image(); b.resize(sh+80);
    put(b,32,4,sh); put(b,46,2,40); put(b,48,2,2);
    put(b,data_ph,4,4); put(b,data_ph+4,4,note); put(b,data_ph+8,4,0);
    put(b,data_ph+16,4,len); put(b,data_ph+20,4,0); put(b,data_ph+24,4,4); put(b,data_ph+28,4,16);
    put(b,ns+4,4,7); put(b,ns+16,4,note); put(b,ns+20,4,len); put(b,ns+32,4,16);
    put(b,note,4,8); put(b,note+4,4,6); put(b,note+8,4,1);
    constexpr char owner[]="SPUNAME"; constexpr char desc[]="probe";
    for(unsigned i=0;i<sizeof(owner);++i) b[note+12+i]=owner[i];
    for(unsigned i=0;i<sizeof(desc);++i) b[note+20+i]=desc[i];
    Memory mem(Spu::local_size);
    mem.write(0,4,0x44339911); // neither note nor metadata is copied to p_vaddr=0
    REQUIRE(load_spu_elf(b,mem) && mem.read(0,4)==0x44339911);
    auto invalid=[&](unsigned pos,unsigned n,std::uint32_t val,S status) {
        auto wrong=b; put(wrong,pos,n,val);
        mem.write(0x100,4,0x11223344);
        REQUIRE(load_spu_elf(wrong,mem).status==status);
        REQUIRE(mem.read(0x100,4)==0x11223344 && mem.read(0,4)==0x44339911);
    };
    for(auto offset:{0u,4u,8u}) invalid(note+offset,4,0xffffffffu,S::unsupported_section);
    invalid(note+12,1,0x77,S::unsupported_section); // unrelated note owner
    invalid(note+20,1,0,S::unsupported_section); // interior NUL
    invalid(note+25,1,'X',S::unsupported_section); // unterminated descriptor
    invalid(note+27,1,1,S::unsupported_section); // padding
    invalid(ns+8,4,2,S::unsupported_section); // no allocated notes
    invalid(ns+16,4,0xfffffff0u,S::unsupported_section);
    invalid(ns+32,4,8,S::unsupported_section);
    for(auto offset:{24u,28u,36u}) invalid(ns+offset,4,1,S::unsupported_section);
    invalid(data_ph,4,0,S::unsupported_section); // missing NOTE PH
    for(auto offset:{4u,8u,12u,16u,20u,24u,28u})
        invalid(data_ph+offset,4,1,S::unsupported_program_header);
    invalid(code_ph+4,4,note,S::unsupported_program_header); // note/file-backed LOAD overlap
    auto duplicate=b; duplicate.resize(sh+120);put(duplicate,48,2,3);
    for(unsigned i=0;i<40;++i)duplicate[ns+40+i]=b[ns+i];
    REQUIRE(load_spu_elf(duplicate,mem).status==S::unsupported_section);
}

void legacy_fixed_name_profile() {
    // Owned exact-layout note; the bytes are opaque (not a host/guest filename).
    constexpr unsigned note=0x100, sh=0x140, ns=sh+40, len=52;
    auto b=image(); b.resize(sh+80);
    put(b,32,4,sh); put(b,46,2,40); put(b,48,2,2);
    put(b,data_ph,4,4); put(b,data_ph+4,4,note); put(b,data_ph+8,4,0);
    put(b,data_ph+16,4,len); put(b,data_ph+20,4,len); put(b,data_ph+24,4,4); put(b,data_ph+28,4,16);
    put(b,ns+4,4,7); put(b,ns+16,4,note); put(b,ns+20,4,len); put(b,ns+32,4,16);
    put(b,note,4,8); put(b,note+4,4,32); put(b,note+8,4,1);
    constexpr char owner[]="SPUNAME";
    for(unsigned i=0;i<sizeof(owner);++i)b[note+12+i]=owner[i];
    for(unsigned i=0;i<32;++i)b[note+20+i]=static_cast<std::uint8_t>(0x20+i);
    constexpr auto legacy=SpuElfNoteProfile::legacy_fixed32;
    Memory untouched(Spu::local_size);
    for(unsigned i=0;i<Spu::local_size;i+=4)untouched.write(i,4,0xdeadbeefu+i);
    const auto same=[](Memory& a,Memory& z) {
        for(unsigned i=0;i<Spu::local_size;i+=4) REQUIRE(a.read(i,4)==z.read(i,4));
    };
    auto strict=untouched;
    REQUIRE(load_spu_elf(b,strict).status==S::unsupported_section);
    same(strict,untouched);
    auto accepted=untouched;
    REQUIRE(load_spu_elf(b,accepted,legacy).entry==0x104);
    auto expected=untouched;
    expected.copy(0x100,std::span(b).subspan(0x90,0x10));
    same(accepted,expected);
    // Exact unaffected GNU profile is still accepted in opt-in mode.
    auto ordinary=b;
    put(ordinary,note+20+31,1,0); // descriptor bytes 0..30, trailing NUL
    put(ordinary,data_ph+20,4,0);
    auto gnu=untouched; REQUIRE(load_spu_elf(ordinary,gnu,legacy)); same(gnu,expected);
    auto invalid=[&](unsigned pos,unsigned n,std::uint32_t val,S status) {
        auto wrong=b;put(wrong,pos,n,val);
        auto mem=untouched;
        REQUIRE(load_spu_elf(wrong,mem,legacy).status==status);
        same(mem,untouched);
    };
    for(auto offset:{0u,4u,8u})invalid(note+offset,4,0xffffffffu,S::unsupported_section);
    invalid(note+12,1,0,S::unsupported_section);
    for(auto val:{0u,0x1fu,0x7fu,0x80u,0xffu})invalid(note+27,1,val,S::unsupported_section);
    invalid(note+51,1,0x1f,S::unsupported_section);
    for(auto offset:{8u,12u,24u,28u,36u})invalid(ns+offset,4,1,S::unsupported_section);
    invalid(ns+32,4,8,S::unsupported_section);
    invalid(ns+20,4,len+4,S::unsupported_section);
    invalid(ns+16,4,0xfffffff0u,S::unsupported_section);
    invalid(data_ph,4,0,S::unsupported_section);
    for(auto offset:{4u,8u,12u,16u,20u,24u,28u})
        invalid(data_ph+offset,4,1,S::unsupported_program_header);
    invalid(data_ph+20,4,0,S::unsupported_program_header); // no GNU memsz variant
    invalid(code_ph+4,4,note,S::unsupported_program_header); // LOAD overlap
    auto duplicate=b;duplicate.resize(sh+120);put(duplicate,48,2,3);
    for(unsigned i=0;i<40;++i)duplicate[ns+40+i]=b[ns+i];
    auto mem=untouched; REQUIRE(load_spu_elf(duplicate,mem,legacy).status==S::unsupported_section);
    same(mem,untouched);
    // Malformed/truncated section table and note bytes remain transactional.
    for(unsigned n=note;n<b.size();++n){
        auto truncated=untouched;
        REQUIRE(!load_spu_elf(std::span(b).first(n),truncated,legacy));
        same(truncated,untouched);
    }
}

void spu_link_return_and_hint() {
    Spu spu;
    constexpr auto mask=Spu::local_size-1;
    auto at=[&](std::uint32_t pc,std::uint32_t word) {
        spu.pc=pc;spu.local.write(pc,4,word);return spu.step();
    };
    // True wrap through the 18-bit LS boundary, both directions, plus zero displacement.
    auto brsl=[](unsigned rt,unsigned imm) {return 0x33000000u|((imm&0xffffu)<<7)|rt;};
    spu.gpr[127].fill(0xffffffffu);
    REQUIRE(at(0,brsl(127,0xffff)).reason==Stop::running && spu.pc==mask-3);
    REQUIRE(spu.gpr[127]==(Spu::Quad{4,0,0,0}));
    REQUIRE(at(mask-3,brsl(127,1)).reason==Stop::running && spu.pc==0);
    REQUIRE(spu.gpr[127]==Spu::Quad{});
    REQUIRE(at(0x80,brsl(3,0)).reason==Stop::running && spu.pc==0x80);
    REQUIRE(spu.gpr[3]==(Spu::Quad{0x84,0,0,0}));
    REQUIRE(at(0x100,brsl(3,0x8000)).reason==Stop::running && spu.pc==0x20100);
    spu.gpr[76]={0xfffc1237,0x200,0x400,0x800};
    auto regs=spu.gpr;
    constexpr auto bi=0x35000000u|(76u<<7);
    REQUIRE(at(0x200,bi).reason==Stop::running && spu.pc==0x1234 && regs==spu.gpr);
    for(unsigned ro:{0u,1u,255u,256u,511u}) {
        auto hbr=0x35800000u|((ro>>7)<<14)|(76u<<7)|(ro&127u);
        REQUIRE(at(0x300,hbr).reason==Stop::running && spu.pc==0x304 && regs==spu.gpr);
    }
    // No implicit handling of interrupt variants, malformed prefetch RO or reserved bits.
    for(auto w:{bi|1u, bi|(1u<<18), bi|(1u<<19), bi|(3u<<18), bi|(1u<<20),
               0x35900001u,0x35810000u}) {
        auto r=at(0x400,w);
        REQUIRE(r.reason==Stop::unsupported && !r.retired && spu.pc==0x400 && regs==spu.gpr);
    }
}

}

int main() {
    gnu_name_note_profile();
    legacy_fixed_name_profile();
    spu_link_return_and_hint();
    load_program_data_and_zero_bss();
    reject_nonprofile_headers();
    reject_tail_before_mutating_earlier_segment();
    rejects_entry_outside_full_word_of_executable_file_bytes();
    section_table_is_optional_and_only_static_metadata_is_allowed();
    std::cout << "8/8 SPU ELF and call/return cases passed\n";
}

