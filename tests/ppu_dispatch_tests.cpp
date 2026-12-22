#include "cellseed/cpu.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string_view>

using namespace cellseed;
namespace {
std::uint64_t cases;
bool dump;

Result singles(Ppu& cpu, Memory& mem, std::uint64_t budget) {
    std::uint64_t n = 0;
    while (n < budget) {
        auto r = cpu.step(mem);
        n += r.retired;
        if (r.reason != Stop::running) {
            r.retired = n;
            return r;
        }
    }
    return {Stop::budget, n, cpu.pc, 0};
}
bool same(const Result& a, const Result& b) {
    return a.reason == b.reason && a.retired == b.retired && a.opcode == b.opcode &&
           a.pc == b.pc && a.detail == b.detail;
}
void check(const Ppu& first, const Memory& before, unsigned budget) {
    auto fast = first, ref = first;
    auto mem = before, other = before;
    const auto a = fast.run(mem, budget), b = singles(ref, other, budget);
    ++cases;
    if (!same(a,b) || fast.gpr != ref.gpr || fast.pc != ref.pc || fast.ctr != ref.ctr ||
        fast.lr != ref.lr || fast.cr != ref.cr || fast.xer != ref.xer ||
        fast.fpr != ref.fpr || fast.vr != ref.vr || fast.fpscr != ref.fpscr || fast.vscr != ref.vscr)
        throw std::runtime_error("dispatch state mismatch");
    if (dump) {
        std::cout << unsigned(a.reason) << ' ' << a.retired << ' ' << a.pc << ' ' << a.opcode
                  << ' ' << a.detail << ' ' << fast.pc << ' ' << fast.lr << ' ' << fast.ctr
                  << ' ' << fast.cr << ' ' << fast.xer;
        for (auto v : fast.gpr) std::cout << ' ' << v;
    }
    for (unsigned i=0; i!=mem.size(); ++i) {
        const auto v = mem.read(i,1);
        if (v != other.read(i,1)) throw std::runtime_error("dispatch memory mismatch");
        if (dump) std::cout << ' ' << v;
    }
    if (dump) std::cout << '\n';
}
std::uint32_t d(unsigned op, unsigned t, unsigned a, std::uint32_t imm) {
    return (op<<26) | (t<<21) | (a<<16) | (imm & 65535u);
}

void special() {
    // The guest replaces the *next* instruction with sc, and then with
    // an unsupported word. Both must be fetched after the store in run().
    for (const auto word : {0x44000002u, 0u, 0x3860002au}) {
        Ppu p; Memory m(64);
        p.gpr[5] = word;
        m.write(0,4,d(36,5,0,4)); m.write(4,4,0x48000000u); m.write(8,4,0x44000002u);
        check(p,m,0); check(p,m,1); check(p,m,2); check(p,m,8);
        const auto r=p.run(m,8);
        if (m.read(4,4)!=word ||
            (word==0 && (r.reason!=Stop::unsupported || r.retired!=1 || p.pc!=4)) ||
            (word==0x44000002u && (r.reason!=Stop::syscall || r.retired!=2 || p.pc!=8)) ||
            (word==0x3860002au && (r.reason!=Stop::syscall || r.retired!=3 || p.gpr[3]!=42)))
            throw std::runtime_error("guest self-modifying store not observed");
    }
    Ppu p; Memory m(64);
    for (const auto word : {0x44000001u, 0x44000002u, 0x4200fffcu, 0x48000000u,
                            0x4e800020u, 0x4e800420u, d(33,2,2,4), d(37,3,2,0), d(32,3,2,0)}) {
        p.pc=0; p.gpr[2]=63; p.lr=123; p.ctr=3;
        m.write(0,4,d(14,3,0,5)); m.write(4,4,word);
        for (unsigned n : {0u,1u,2u,3u,30u}) check(p,m,n);
    }
    for (auto pc : {1ull, 2ull, 64ull, 0xfffffffffffffffcull}) {
        p.pc=pc; check(p,m,0); check(p,m,1);
    }
}

void generated() {
    // Reproducible, bounded unit inputs; use unsigned arithmetic for raw words.
    std::mt19937 rng(13294317);
    constexpr std::array<unsigned,14> ops{7,10,11,12,13,14,15,24,25,26,27,28,29,31};
    for (unsigned seq=0; seq!=90; ++seq) {
        Memory m(256); Ppu p;
        for (auto& v:p.gpr) v=(std::uint64_t{rng()}<<32) | rng();
        p.ctr=3; p.cr=static_cast<std::uint32_t>(rng()); p.xer=static_cast<std::uint32_t>(rng());
        p.gpr[20]=192;
        for (unsigned i=0;i!=32;++i) {
            const auto imm=static_cast<std::uint32_t>(rng());
            const unsigned rt=unsigned(rng()%16), ra=unsigned(rng()%16), op=ops[rng()%ops.size()];
            auto w=d(op,rt,ra,imm);
            if (op==31) {
                constexpr std::array<unsigned,5> xo{28,316,444,266,40};
                w=(31u<<26)|(rt<<21)|(ra<<16)|(unsigned(rng()%16)<<11)|(xo[rng()%5]<<1)|(imm&1u);
            }
            if ((op==10 || op==11)) w&=~(1u<<22);
            if ((i%7)==2) w=d(36,rt,20,imm&15u);
            if ((i%7)==3) w=d(32,rt,20,imm&15u);
            if (i==26) w=0x4200fff0u;
            m.write(4*i,4,w);
        }
        m.write(128,4,0x44000002u);
        for (const unsigned n : {0u,1u,7u,27u,31u,33u,41u,80u}) check(p,m,n);
    }
}
}
int main(int argc, char** argv) {
    dump=argc==2 && std::string_view(argv[1])=="--dump";
    if (argc>1 && !dump) return 2;
    try {
        special(); generated();
        if (!dump) std::cout << cases << " dispatch snapshots matched step-by-step reference\n";
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
}
