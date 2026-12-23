#include "cellseed/cpu.hpp"
#include "cellseed/elf.hpp"
#include "cellseed/sha256.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace cellseed;
namespace {
constexpr auto u64_max = std::numeric_limits<std::uint64_t>::max();
#define EXPECT(e) do { if (!(e)) throw std::runtime_error(std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": " #e); } while (false)

void code(Memory& mem, std::uint64_t addr, std::initializer_list<std::uint32_t> words) {
    for (const auto w : words) {
        mem.write(addr, 4, w);
        addr += 4;
    }
}
constexpr std::uint32_t d(unsigned op, unsigned t, unsigned a, int imm) {
    return op << 26 | t << 21 | a << 16 | (static_cast<std::uint32_t>(imm) & 0xffffu);
}
constexpr std::uint32_t x(unsigned xo, unsigned t, unsigned a, unsigned b, unsigned rc = 0) {
    return (31u << 26) | t << 21 | a << 16 | b << 11 | xo << 1 | rc;
}
constexpr std::uint32_t si16(unsigned op, unsigned t, int imm) {
    return op << 23 | (static_cast<std::uint32_t>(imm) & 0xffffu) << 7 | t;
}
constexpr std::uint32_t si10(unsigned op, unsigned t, unsigned a, int imm) {
    return op << 24 | (static_cast<std::uint32_t>(imm) & 0x3ffu) << 14 | a << 7 | t;
}
constexpr std::uint32_t sx(unsigned op, unsigned t, unsigned a, unsigned b) {
    return op << 21 | b << 14 | a << 7 | t;
}

void be_memory_and_bounds() {
    Memory mem(32);
    mem.write(3, 8, 0x1122334455667788ull);
    EXPECT(mem.read(3, 1) == 0x11);
    EXPECT(mem.read(4, 2) == 0x2233);
    EXPECT(mem.read(6, 4) == 0x44556677);
    EXPECT(mem.read(3, 8) == 0x1122334455667788ull);
    EXPECT(mem.covers(32, 0));
    EXPECT(!mem.covers(32, 1));
    EXPECT(!mem.covers(u64_max, 4));
    mem.write(30, 2, 0xbeef);
    try {
        mem.write(30, 4, 0);
        EXPECT(false);
    } catch (const std::out_of_range&) {}
    EXPECT(mem.read(30, 2) == 0xbeef);
}

void ppu_wrapping_and_record() {
    Ppu p;
    Memory m(256);
    p.gpr[0] = 0xaaffu;
    p.gpr[1] = 0xffff'ffff'ffff'ffffull;
    p.gpr[2] = 1;
    p.xer = 0x80000000u;
    code(m, 0, {
        d(14, 3, 0, -1),                 // li r3,-1; RA=0 means zero
        d(15, 4, 0, -1),                 // lis r4,-1
        x(266, 5, 1, 2, 1),             // add. r5,r1,r2
        d(13, 6, 1, 1),                  // addic. r6,r1,1
        d(14, 7, 0, 0x1234),             // li r7,0x1234
        d(26, 7, 8, 0x1234),             // xori r8,r7,0x1234
        d(7, 9, 0, -2),                  // mulli r9,r0,-2; RA=0 is a real register
        0x44000002u,
    });
    const auto r = p.run(m, 50);
    EXPECT(r.reason == Stop::syscall && r.retired == 8);
    EXPECT(p.gpr[3] == u64_max && p.gpr[4] == 0xffff'ffff'ffff'0000ull);
    EXPECT(p.gpr[5] == 0 && p.gpr[6] == 0 && p.gpr[8] == 0);
    EXPECT(p.gpr[9] == std::uint64_t{0} - 2 * p.gpr[0]);
    EXPECT(p.xer == 0xa0000000u && (p.cr >> 28) == 3);
}
void ppu_comparison_and_ctr() {
    Ppu p;
    Memory m(128);
    p.gpr[3] = 0xffff'ffff'0000'0001ull;
    p.ctr = 4;
    code(m, 0, {
        0x2d830001u, // cmpwi cr3,r3,1
        0x2da30001u, // cmpdi cr3,r3,1
        d(14, 4, 4, 1),
        0x4200fffcu, // bdnz -4
        0x418c0008u, // bt CR bit 12 (CR3 LT), +8
        d(14, 4, 4, 100),
        0x44000002u,
    });
    EXPECT(p.step(m).reason == Stop::running && ((p.cr >> 16) & 15u) == 2);
    EXPECT(p.step(m).reason == Stop::running && ((p.cr >> 16) & 15u) == 8);
    EXPECT(p.run(m, 20).reason == Stop::syscall);
    EXPECT(p.ctr == 0 && p.gpr[4] == 4);
}
void ppu_link_and_indirect() {
    Ppu p;
    Memory m(128);
    code(m, 0, {
        0x48000011u, // bl +16
        0x4800001au, // ba 24
        0u, 0u,
        d(14, 3, 0, 42),
        0x4e800020u, // blr
        0x4e800420u, // bctr
        0u,
        0x44000002u,
    });
    p.ctr = 34; // target instruction address is masked to 32
    EXPECT(p.run(m, 8).reason == Stop::syscall);
    EXPECT(p.lr == 4 && p.gpr[3] == 42 && p.pc == 36);
}
void ppu_load_store_and_fault() {
    Ppu p;
    Memory m(256);
    p.gpr[1] = 0xf0;
    p.gpr[3] = 0xfedcba9876543210ull;
    m.write(0xe4, 2, 0x8001);
    m.write(0xe8, 4, 0x80000001u);
    code(m, 0, {
        d(62, 3, 1, -7), // stdu r3,-8(r1)
        d(58, 4, 1, 0),  // ld r4,0(r1)
        d(42, 5, 1, -4), // lha r5,-4(r1)
        d(58, 6, 1, 2),  // lwa r6,0(r1)
        d(33, 1, 1, 4),  // invalid lwzu destination = base
    });
    auto r = p.run(m, 10);
    EXPECT(r.reason == Stop::unsupported && r.retired == 4 && p.pc == 16);
    EXPECT(p.gpr[1] == 0xe8 && p.gpr[4] == p.gpr[3]);
    EXPECT(p.gpr[5] == 0xffff'ffff'ffff'8001ull);
    EXPECT(p.gpr[6] == 0xffff'ffff'fedc'ba98ull);
    p.gpr[1] = 248;
    p.gpr[6] = 123;
    m.write(16, 4, d(33, 6, 1, 8));
    r = p.step(m);
    EXPECT(r.reason == Stop::memory && r.retired == 0 && p.gpr[1] == 248 && p.gpr[6] == 123 && p.pc == 16);
}
void ppu_budget_and_self_modifying_code() {
    Ppu p;
    Memory m(16);
    m.write(0, 4, 0x48000000u);
    auto r = p.run(m, 123);
    EXPECT(r.reason == Stop::budget && r.pc == 0 && r.retired == 123);
    m.write(0, 4, 0x44000002u);
    EXPECT(p.run(m, 1).reason == Stop::syscall);
    p.pc = 3;
    EXPECT(p.step(m).reason == Stop::alignment);
    p.pc = 16;
    EXPECT(p.step(m).reason == Stop::memory);
}
void ppu_branch_link_on_unmet_condition() {
    Ppu p;
    Memory m(16);
    // beql +8; CR0.EQ is clear, and LK still records CIA+4.
    code(m, 0, {0x41820009u, 0x44000002u});
    const auto r = p.run(m, 2);
    EXPECT(r.reason == Stop::syscall && r.pc == 4 && p.lr == 4);
}
void spu_word_lanes_and_zero_register() {
    Spu s;
    s.gpr[1] = {0, 3, 0xffff'ffffu, 0x8000'0000u};
    s.gpr[127] = {1, 2, 3, 4};
    code(s.local, 0, {
        sx(0x0c0, 0, 1, 127),
        si10(0x1c, 4, 0, -1),
        si10(0x44, 5, 4, -1),
        sx(0x241, 6, 4, 5),
        0x00003abcu,
    });
    const auto r = s.run(10);
    EXPECT(r.reason == Stop::signal && r.retired == 5 && r.detail == 0x3abc && s.pc == 20);
    EXPECT((s.gpr[0] == Spu::Quad{1, 5, 2, 0x8000'0004u}));
    EXPECT((s.gpr[4] == Spu::Quad{0, 4, 1, 0x8000'0003u}));
    EXPECT((s.gpr[5] == Spu::Quad{0xffff'ffffu, 0xffff'fffbu, 0xffff'fffeu, 0x7fff'fffcu}));
    EXPECT((s.gpr[6] == Spu::Quad{0xffff'ffffu, 0xffff'ffffu, 0xffff'ffffu, 0xffff'ffffu}));
}
void spu_quadword_endian_and_wrapping() {
    Spu s;
    s.pc = 0x100;
    s.gpr[1] = {3, 0, 0, 0};
    s.gpr[2] = {0x0123'4567u, 0x89ab'cdefu, 0xfedc'ba98u, 0x7654'3210u};
    code(s.local, s.pc, {
        si10(0x24, 2, 1, -1), // stqd $2,-16($1), wraps to last quadword
        si10(0x34, 3, 1, -1),
        si16(0x041, 2, 0x100), // stqa $2,0x400
        si16(0x061, 4, 0x100),
        0,
    });
    EXPECT(s.run(10).reason == Stop::signal);
    EXPECT(s.gpr[2] == s.gpr[3] && s.gpr[2] == s.gpr[4]);
    EXPECT(s.local.read(Spu::local_size - 16, 8) == 0x0123'4567'89ab'cdefull);
    EXPECT(s.local.read(0x408, 8) == 0xfedc'ba98'7654'3210ull);
}
void spu_pc_branches() {
    Spu s;
    s.gpr[1] = {0, 1, 1, 1};
    code(s.local, 0, {
        si16(0x040, 1, 2), // brz examines only lane 0
        0u,
        si16(0x081, 2, 3),
        si10(0x1c, 2, 2, -1),
        si16(0x042, 2, -1),
        si16(0x064, 0, 0),
    });
    const auto r = s.run(16);
    EXPECT(r.reason == Stop::budget && r.pc == 20 && r.retired == 16);
    EXPECT((s.gpr[2] == Spu::Quad{0, 0, 0, 0}));
    // Mask next PC as it wraps through the end of local storage.
    s.pc = Spu::local_size - 4;
    s.local.write(s.pc, 4, 1u << 21); // lnop
    EXPECT(s.step().reason == Stop::running && s.pc == 0);
    s.local.write(0, 4, 0x6b814203u); // DFMA remains unsupported; 0xffffffff is legal FMS r127,...
    EXPECT(s.step().reason == Stop::unsupported && s.pc == 0);
}
void put(std::vector<std::uint8_t>& b, unsigned pos, unsigned n, std::uint64_t value) {
    while (n > 0) {
        b.at(pos + --n) = static_cast<std::uint8_t>(value);
        value >>= 8;
    }
}
std::vector<std::uint8_t> sample_elf() {
    std::vector<std::uint8_t> data(0x200);
    data[0] = 0x7f; data[1] = 'E'; data[2] = 'L'; data[3] = 'F';
    data[4] = 2; data[5] = 2; data[6] = 1;
    put(data, 16, 2, 2); put(data, 18, 2, 21); put(data, 20, 4, 1);
    put(data, 24, 8, 0x400); put(data, 32, 8, 64); put(data, 52, 2, 64);
    put(data, 54, 2, 56); put(data, 56, 2, 1);
    constexpr unsigned p = 64;
    put(data, p, 4, 1); put(data, p + 4, 4, 5);
    put(data, p + 8, 8, 0x100); put(data, p + 16, 8, 0x400);
    put(data, p + 32, 8, 8); put(data, p + 40, 8, 16); put(data, p + 48, 8, 0x100);
    put(data, 0x100, 4, 0x3860002au); put(data, 0x104, 4, 0x44000002u);
    return data;
}
void elf_load_and_bss() {
    Memory m(4096);
    m.write(0x408, 8, u64_max);
    const auto img = sample_elf();
    const auto r = load_elf(img, m);
    EXPECT(r && r.entry == 0x400 && r.toc == 0 && m.read(0x408, 8) == 0);
    Ppu p;
    p.pc = r.entry;
    EXPECT(p.run(m, 2).reason == Stop::syscall && p.gpr[3] == 42);
}
void elf_validation_does_not_mutate_memory() {
    Memory m(4096);
    m.write(0x400, 8, u64_max);
    const auto good = sample_elf();
    for (std::size_t n = 0; n < 0x108; ++n) {
        EXPECT(!load_elf(std::span(good).first(n), m));
        EXPECT(m.read(0x400, 8) == u64_max);
    }
    const auto expect_bad = [&](unsigned pos, unsigned width, std::uint64_t val) {
        auto img = good;
        put(img, pos, width, val);
        EXPECT(!load_elf(img, m));
        EXPECT(m.read(0x400, 8) == u64_max);
    };
    expect_bad(18, 2, 62);  // x86_64
    expect_bad(24, 8, 0x408); // non-file-backed entry
    expect_bad(32, 8, u64_max - 30); // overflowing PH range
    expect_bad(68, 4, 4); // no execute flag
    expect_bad(72, 8, u64_max); // overflowing file offset
    expect_bad(80, 8, 0x1000); // too far in guest memory
    expect_bad(96, 8, u64_max); // filesz
    expect_bad(112, 8, 12); // non-power-of-two alignment
}
// Magic recognition alone cannot grant access to data or change guest state.
void elf_format_refusals() {
    Memory mem(4096);
    mem.write(0x400,8,u64_max);
    mem.set_image_writable({{0x300,8}});
    const auto elf=sample_elf();
    const std::array<std::uint8_t,4> sce_magic{'S','C','E',0};
    auto wrapped=std::vector<std::uint8_t>(sce_magic.begin(),sce_magic.end());
    wrapped.insert(wrapped.end(),elf.begin(),elf.end());
    const auto reject=[&](std::span<const std::uint8_t> data,const char* why) {
        const auto result=load_elf(data,mem);
        EXPECT(!result && result.error==why && result.entry==0);
        EXPECT(mem.read(0x400,8)==u64_max && mem.valid_output(0x300,8));
    };
    for(std::size_t n=0;n<4;++n) {
        reject(std::span(elf).first(n),"truncated executable format signature; guest not started");
        reject(std::span(sce_magic).first(n),"truncated executable format signature; guest not started");
    }
    for(std::size_t n=4;n<64;++n) {
        reject(std::span(elf).first(n),"incomplete or unsupported ELF64 header; guest not started");
        reject(std::span(wrapped).first(n),"SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started");
    }
    // Even an owned valid ELF immediately after the SCE magic is not loaded.
    reject(wrapped,"SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started");
    wrapped[0]=0;
    reject(wrapped,"unrecognized executable signature; expected a plaintext ELF file; guest not started");
}
// Generated entirely here; no upstream ELF bytes are used in release tests.
void elf_cell_lv2_empty_loads() {
    auto good = sample_elf();
    good[7] = 0x66;
    put(good, 56, 2, 3);
    // Two empty PT_LOADs at VA=PA=0; file cursor 0x108, align=64 KiB.
    for (unsigned off : {120u, 176u}) {
        put(good,off,4,1); put(good,off+4,4,off==120 ? 4 : 6);
        put(good,off+8,8,0x108); put(good,off+48,8,0x10000);
    }
    Memory mem(4096);
    mem.write(0,8,0xabad1dea);
    auto accepted=load_elf(good,mem);
    EXPECT(accepted && accepted.entry==0x400 && mem.read(0,8)==0xabad1dea);
    EXPECT(!mem.valid_output(8,4));
    Ppu p; p.pc=accepted.entry;
    EXPECT(p.run(mem,5).reason==Stop::syscall && p.gpr[3]==42);
    auto third=good;
    put(third,176+4,4,0x06600006u); // third observed flag word includes CELL bits
    EXPECT(load_elf(third,mem));
    auto reject = [&](unsigned pos,unsigned n,std::uint64_t value,const char* why) {
        auto img=good; put(img,pos,n,value);
        mem.write(0x400,8,u64_max); mem.set_image_writable({{0x300,8}});
        const auto r=load_elf(img,mem);
        EXPECT(!r && r.error==why && mem.read(0x400,8)==u64_max && mem.read(0,8)==0xabad1dea);
        EXPECT(mem.valid_output(0x300,8)); // failed load cannot replace old output map
    };
    const char* alignment="invalid PT_LOAD alignment";
    reject(7,1,0,alignment);                     // not CELL_LV2
    reject(8,1,1,alignment);                     // different ABI version
    reject(120+4,4,0x08000006u,alignment);      // not a known set of OS-specific flags
    reject(120+4,4,5,alignment);                 // executable form not observed
    reject(120+16,8,4,alignment);                // nonzero VA
    reject(120+24,8,4,alignment);                // nonzero PA
    reject(120+48,8,0x3000,alignment);           // malformed alignment
    reject(120+40,8,1,alignment);                // real BSS still requires congruence
    reject(120+32,8,1,"invalid PT_LOAD file or guest memory range");
    reject(120+8,8,good.size()+1,"invalid PT_LOAD file or guest memory range");
    reject(24,8,0,"entry is not a file-backed executable instruction");
    auto tls=good; put(tls,176,4,7); put(tls,176+40,8,4);
    const auto stopped=load_elf(tls,mem);
    EXPECT(!stopped && stopped.error=="PT_TLS thread-local storage is not supported: phdr=2 filesz=0 memsz=4");
    EXPECT(mem.read(0x400,8)==u64_max && mem.valid_output(0x300,8));
}
void sha256_fixture_pins() {
    EXPECT(sha256_hex({})=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::array<std::uint8_t,3> abc{'a','b','c'};
    EXPECT(sha256_hex(abc)=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::vector<std::uint8_t> million(1'000'000,'a');
    EXPECT(sha256_hex(million)=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    const std::array<std::pair<std::size_t,const char*>,12> padding{{
        {1,"6e340b9cffb37a989ca544e6bb780a2c78901d3fb33738768511a30617afa01d"},
        {55,"463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59"},
        {56,"da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562"},
        {57,"2fe741af801cc238602ac0ec6a7b0c3a8a87c7fc7d7f02a3fe03d1c12eac4d8f"},
        {63,"29af2686fd53374a36b0846694cc342177e428d1647515f078784d69cdb9e488"},
        {64,"fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108"},
        {65,"4bfd2c8b6f1eec7a2afeb48b934ee4b2694182027e6d0fc075074f2fabb31781"},
        {119,"da18797ed7c3a777f0847f429724a2d8cd5138e6ed2895c3fa1a6d39d18f7ec6"},
        {120,"f52b23db1fbb6ded89ef42a23ce0c8922c45f25c50b568a93bf1c075420bbb7c"},
        {127,"92ca0fa6651ee2f97b884b7246a562fa71250fedefe5ebf270d31c546bfea976"},
        {128,"471fb943aa23c511f6f72f8d1652d9c880cfa392ad80503120547703e56a2be5"},
        {256,"40aff2e9d2d8922e47afd4648e6967497158785fbd1da870e7110266bf944880"},
    }};
    for(const auto& [size,expected]:padding){
        std::vector<std::uint8_t> input(size);
        for(std::size_t i=0;i<size;++i)input[i]=static_cast<std::uint8_t>(i);
        EXPECT(sha256_hex(input)==expected);
    }
}

void elf_overlap_and_v1_descriptor() {
    Memory m(4096);
    auto img = sample_elf();
    put(img, 56, 2, 2);
    std::copy_n(img.begin() + 64, 56, img.begin() + 120);
    EXPECT(!load_elf(img, m));
    put(img, 56, 2, 1);
    put(img, 24, 8, 0x408);
    put(img, 96, 8, 32);
    put(img, 104, 8, 32);
    put(img, 0x108, 8, 0x400);
    put(img, 0x110, 8, 0x800);
    put(img, 0x118, 8, 0x900);
    const auto r = load_elf(img, m, {.elf_v1_descriptor = true});
    EXPECT(r && r.entry == 0x400 && r.toc == 0x800 && r.environment == 0x900);
    put(img, 0x108, 8, 0x3fc);
    EXPECT(!load_elf(img, m, {.elf_v1_descriptor = true}));
}
}

int main() {
    using Test = void (*)();
    using Case = std::pair<const char*, Test>;
    const std::array cases{
        Case{"memory/endian and bounds", be_memory_and_bounds},
        Case{"PPU/wrapping and CR0/XER", ppu_wrapping_and_record},
        Case{"PPU/signed comparisons and CTR", ppu_comparison_and_ctr},
        Case{"PPU/link and indirect branches", ppu_link_and_indirect},
        Case{"PPU/load store and restartable fault", ppu_load_store_and_fault},
        Case{"PPU/limit and self-modifying code", ppu_budget_and_self_modifying_code},
        Case{"PPU/link even if branch not taken", ppu_branch_link_on_unmet_condition},
        Case{"SPU/SIMD lanes and STOP signal", spu_word_lanes_and_zero_register},
        Case{"SPU/aligned big-endian quads", spu_quadword_endian_and_wrapping},
        Case{"SPU/branch lane and PC wrap", spu_pc_branches},
        Case{"ELF/PT_LOAD and BSS", elf_load_and_bss},
        Case{"ELF/invalid range no mutation", elf_validation_does_not_mutate_memory},
        Case{"ELF/format refusal no mutation", elf_format_refusals},
        Case{"ELF/CELL_LV2 empty headers vs real TLS", elf_cell_lv2_empty_loads},
        Case{"ELF/overlap and ELFv1 entry", elf_overlap_and_v1_descriptor},
        Case{"SHA-256/fixture identity", sha256_fixture_pins},
    };
    std::size_t passed = 0;
    for (const auto& [title, test] : cases) {
        try { test(); ++passed; std::cout << "ok  " << title << '\n'; }
        catch (const std::exception& e) { std::cerr << "FAIL  " << title << ": " << e.what() << '\n'; }
    }
    std::cout << passed << "/" << cases.size() << " cases passed\n";
    return passed == cases.size() ? 0 : 1;
}

