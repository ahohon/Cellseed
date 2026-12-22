#include "cellseed/lv2.hpp"

#include <cstdlib>
#include <stdexcept>
#include <initializer_list>
#include <iostream>
#include <limits>

using namespace cellseed;
namespace {
constexpr std::uint32_t sc = 0x44000002;
void install(Memory& m, std::initializer_list<std::uint32_t> words) {
    unsigned addr = 0;
    for (auto op : words) {
        m.write(addr, 4, op);
        addr += 4;
    }
}
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)

void resumes_getpid_and_uses_a_single_budget() {
    Memory m(64);
    Ppu p;
    Lv2Process guest;
    p.gpr[2] = 0xa442;
    p.gpr[3] = 0xff;
    p.gpr[4] = 0x17;
    p.cr = 0x12345678;
    p.lr = 0x1234;
    install(m, {0x39600001, sc, 0x3863ffff, 0x39600003, sc, 0x38600007});
    auto r = guest.run(p, m, 0);
    REQUIRE(r.cpu.reason == Stop::budget && r.cpu.retired == 0 && p.pc == 0);
    r = guest.run(p, m, 2);
    REQUIRE(r.cpu.reason == Stop::budget && r.cpu.retired == 2 && p.pc == 8);
    REQUIRE(p.gpr[3] == Lv2Process::guest_pid);
    REQUIRE(p.gpr[2] == 0xa442 && p.gpr[4] == 0x17 && p.cr == 0x12345678 && p.lr == 0x1234);
    r = guest.run(p, m, 3);
    REQUIRE(r.cpu.reason == Stop::guest_exit && r.cpu.retired == 3 && r.exit_status == 0);
    REQUIRE(r.cpu.pc == 16 && r.cpu.opcode == sc && r.syscall == 3 && p.pc == 20);
    const auto stopped = guest.run(p, m, 30);
    REQUIRE(stopped.cpu.reason == Stop::guest_exit && stopped.cpu.retired == 0);
    REQUIRE(stopped.cpu.pc == 16 && p.gpr[3] == 0 && p.pc == 20);
}
void rejects_unknown_id_without_truncating_it() {
    Memory m(16);
    Ppu p;
    Lv2Process guest;
    p.gpr[11] = 0x100000001ull;
    p.gpr[3] = 0x77;
    install(m, {sc, 0x38600001});
    auto r = guest.run(p, m, 10);
    REQUIRE(r.cpu.reason == Stop::unhandled_syscall && r.cpu.pc == 0 && r.cpu.opcode == sc);
    REQUIRE(r.cpu.retired == 1 && r.syscall == 0x100000001ull && p.gpr[3] == 0x77 && p.pc == 4);
    p.gpr[11] = 1;
    r = guest.run(p, m, 5);
    REQUIRE(r.cpu.reason == Stop::unhandled_syscall && r.cpu.retired == 0 && r.syscall == 0x100000001ull);
    REQUIRE(p.gpr[3] == 0x77 && p.pc == 4);
}
void interprets_exit_status_as_signed_low_word() {
    Memory m(16);
    Ppu p;
    Lv2Process guest;
    p.gpr[3] = 0x12345678fffffffeull;
    p.gpr[11] = 3;
    install(m, {sc, 0x38600001});
    const auto r = guest.run(p, m, 12);
    REQUIRE(r.cpu.reason == Stop::guest_exit && r.exit_status == -2 && r.cpu.retired == 1);
    REQUIRE(p.gpr[3] == 0x12345678fffffffeull);
}
void preserves_instruction_diagnostic_and_raw_mode() {
    Memory m(16);
    Ppu p;
    Lv2Process guest;
    p.gpr[11] = 1;
    install(m, {0x44000022, sc});
    auto r = guest.run(p, m, 4);
    REQUIRE(r.cpu.reason == Stop::unsupported && r.cpu.pc == 0 && r.cpu.opcode == 0x44000022);
    REQUIRE(r.cpu.retired == 0 && p.pc == 0);
    p.pc = 4;
    const auto raw = p.run(m, 1);
    REQUIRE(raw.reason == Stop::syscall && raw.retired == 1 && p.gpr[3] == 0);
}

void sleep_is_resumable_and_never_early() {
    Memory m(64);
    Ppu p;
    Lv2Process guest;
    p.gpr[11] = 141; p.gpr[3] = 23; p.gpr[7] = 55;
    install(m, {sc, 0x38e70001, 0x39600003, sc});
    const auto a = guest.run(p, m, 99);
    REQUIRE(a.cpu.reason == Stop::timer_wait && a.cpu.retired == 1 && a.cpu.pc == 0);
    REQUIRE(a.syscall == 141 && guest.wake_us() == 23 && p.pc == 4);
    REQUIRE(guest.advance_to(22) && !guest.advance_to(21));
    const auto b = guest.run(p, m, 99);
    REQUIRE(b.cpu.reason == Stop::timer_wait && b.cpu.retired == 0 && p.gpr[7] == 55 && p.pc == 4);
    REQUIRE(guest.advance_to(23));
    const auto c = guest.run(p, m, 0);
    REQUIRE(c.cpu.reason == Stop::budget && c.cpu.retired == 0 && !guest.wake_us() && p.gpr[3] == 0);
    const auto d = guest.run(p, m, 3);
    REQUIRE(d.cpu.reason == Stop::guest_exit && d.cpu.retired == 3 && d.exit_status == 0 && p.gpr[7] == 56);
}
void zero_max_and_invalid_wait_durations() {
    Memory m(8); install(m, {sc, sc});
    for (auto number : {141u, 142u}) {
        Ppu p; Lv2Process guest;
        p.gpr[11] = number;
        const auto z = guest.run(p, m, 1); REQUIRE(z.cpu.reason == Stop::budget && !guest.wake_us());
        p.gpr[3] = 0xffffffffu;
        const auto mx = guest.run(p, m, 1);
        REQUIRE(mx.cpu.reason == Stop::timer_wait && guest.wake_us() == (number == 141 ? 4294967295ull : 4294967295000000ull));
    }
    for (bool overflow : {true,false}) {
        Ppu p; Lv2Process guest; p.gpr[11] = 142; p.gpr[3] = overflow ? 1ull : 0x100000000ull;
        if (overflow) REQUIRE(guest.advance_to(std::numeric_limits<std::uint64_t>::max() - 3));
        const auto r = guest.run(p, m, 2);
        REQUIRE(r.cpu.reason == Stop::model_limit && r.cpu.retired == 1 && !guest.wake_us());
        REQUIRE(guest.run(p,m,1).cpu.retired == 0);
    }
}
void time_outputs_are_u64_be_and_roll_over() {
    Memory m(32); install(m,{sc,sc}); Lv2Process guest; Ppu p;
    p.gpr[11] = 145;
    for (auto us : {999999ull, 1000000ull}) {
        p.gpr[3] = 16; p.gpr[4] = 24;
        REQUIRE(guest.advance_to(us));
        const auto r=guest.run(p,m,1);
        REQUIRE(r.cpu.reason == Stop::budget && p.gpr[3] == 0);
        REQUIRE(m.read(16,8) == us/1000000 && m.read(24,8) == us%1000000*1000);
        REQUIRE(m.read(31,1) == ((us%1000000*1000)&255));
    }
}
void bad_clock_outputs_do_not_partially_write() {
    for (auto second_ptr : {0ull,16ull,17ull,32ull,0xfffffffffffffff8ull}) {
        Memory m(32); install(m,{sc}); m.write(16,8,0xfedcba9876543210ull); Lv2Process guest; Ppu p;
        p.gpr[11] = 145; p.gpr[3] = 16; p.gpr[4] = second_ptr;
        auto r=guest.run(p,m,5);
        REQUIRE(r.cpu.reason==Stop::memory && r.syscall==145 && r.cpu.retired==1);
        REQUIRE(m.read(16,8)==0xfedcba9876543210ull && p.gpr[3]==16);
    }
}

// Invoke actual guest sc instructions rather than calling allocation helpers directly.
struct HeapGuest {
    Memory m{64};
    Lv2Process proc;
    Ppu p;
    HeapGuest() {
        m.set_image_writable({{32, 13}});
        install(m, {sc});
    }
    std::uint64_t call(std::uint32_t nr, std::uint64_t a, std::uint64_t b=0, std::uint64_t c=0) {
        p.pc=0; p.gpr[11]=nr; p.gpr[3]=a; p.gpr[4]=b; p.gpr[5]=c;
        const auto r=proc.run(p,m,1);
        REQUIRE(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.pc==4);
        return p.gpr[3];
    }
    std::uint32_t allocate(std::uint32_t n=65536, std::uint64_t flag=0x200, std::uint64_t out=32) {
        REQUIRE(call(348,n,flag,out)==0);
        return static_cast<std::uint32_t>(m.read(out,4));
    }
};
constexpr auto e_invalid=0xffffffff80010002ull, e_align=0xffffffff80010010ull,
               e_fault=0xffffffff8001000dull, e_nomem=0xffffffff80010004ull;
void heap_allocation_alignment_lifetime_and_reuse() {
    HeapGuest h;
    h.m.write(36,4,0x44556677);
    const auto p=h.allocate(2*65536);
    REQUIRE(p && !(p%65536) && p>=h.m.size());
    REQUIRE(h.m.read(32,1)==(p>>24) && h.m.read(36,4)==0x44556677);
    const auto q=h.allocate(1<<20,0x400);
    REQUIRE(!(q%(1<<20)) && q>=p+2*65536);
    REQUIRE(h.m.read(p,8)==0 && h.m.read(p+2*65536-8,8)==0);
    h.m.write(p,8,0x1020304050607080ull); h.m.write(q,8,987);
    for (auto off : {1u,65536u}) REQUIRE(h.call(349,p+off)==e_invalid);
    REQUIRE(h.call(349,p)==0 && h.call(349,p)==e_invalid);
    REQUIRE(!h.m.covers(p,1) && !h.m.covers(p+65536,1) && h.m.read(q,8)==987);
    REQUIRE(h.allocate(2*65536)==p && h.m.read(p,8)==0 && h.m.read(q,8)==987);
    REQUIRE(h.m.read(0,4)==sc);
}
void heap_fails_without_partial_writes_or_truncation() {
    HeapGuest h; h.m.write(32,8,0xabcdef0123456789ull);
    for (auto out : {0ull, 2ull, 4ull, 31ull, 33ull, 44ull, 48ull, 64ull, 0x100000020ull,
                     0xffffffffffffffffull, 0x30000000ull})
        REQUIRE(h.call(348,65536,0x200,out)==e_fault);
    REQUIRE(h.call(348,0,0x200,32)==e_align);
    REQUIRE(h.call(348,65535,0x200,32)==e_align);
    REQUIRE(h.call(348,65536,0x400,32)==e_align);
    REQUIRE(h.call(348,65536,0x200000200ull,32)==e_invalid);
    REQUIRE(h.call(348,65536,0x600,32)==e_invalid);
    REQUIRE(h.call(348,1ull<<32,0x400,32)==e_nomem);
    REQUIRE(h.call(349,0x130000000ull)==e_invalid);
    REQUIRE(h.m.read(32,8)==0xabcdef0123456789ull && h.m.read(0,4)==sc);
    const auto all=h.allocate(4u<<20,0); // all pages still free after failures
    h.m.write(32,4,0xdeadbeef);
    REQUIRE(h.call(348,65536,0x200,32)==e_nomem && h.m.read(32,4)==0xdeadbeef);
    REQUIRE(h.call(349,all)==0 && !h.m.covers(all,4));
}
void heap_checks_each_page_and_all_copy_endpoints() {
    HeapGuest h;
    const auto a=h.allocate(); const auto b=h.allocate(65536,0x200,a);
    REQUIRE(b==a+65536 && h.m.read(a,4)==b);
    h.m.write(b-4,8,0x0102030405060708ull); // two live adjacent mappings
    REQUIRE(h.m.read(b-4,8)==0x0102030405060708ull);
    Memory other(16); other.write(0,4,0xfedcba98u);
    REQUIRE(h.m.copy_from(a+8,other,0,4) && other.copy_from(4,h.m,a+8,4));
    REQUIRE(other.read(4,4)==0xfedcba98u);
    REQUIRE(h.call(349,b)==0);
    REQUIRE(!h.m.covers(b-4,8) && !h.m.copy_from(b-4,other,0,8));
    REQUIRE(h.m.covers(b,0) && !h.m.covers(b+1,0) && h.m.copy_from(b,other,16,0));
    REQUIRE(!other.copy_from(0,h.m,b-4,8) && other.read(0,8)==0xfedcba98fedcba98ull);
    bool write_fault=false;
    try { h.m.write(b-4,8,0); } catch (const std::out_of_range&) { write_fault=true; }
    REQUIRE(write_fault && h.m.read(b-4,4)==0x01020304);
    REQUIRE(h.call(348,65536,0x200,b)==e_fault);
    REQUIRE(!h.m.covers(UINT64_MAX,8));
    std::uint32_t op=0;
    REQUIRE(!h.m.fetch32(a,op)); // data-only profile: no executable heap
}
void heap_fragmentation_and_isolation() {
    HeapGuest h;
    std::array<std::uint32_t,64> addr{};
    for (auto& a : addr) a=h.allocate();
    for (unsigned i=0;i<addr.size();i+=2) REQUIRE(h.call(349,addr[i])==0);
    REQUIRE(h.call(348,2*65536,0x200,32)==e_nomem);
    HeapGuest other; const auto p=other.allocate();
    REQUIRE(p==addr[0] && !h.m.covers(p,4));
    h.m.write(addr[1],4,123); other.m.write(p,4,987);
    REQUIRE(h.m.read(addr[1],4)==123 && !other.m.covers(addr[1],4));
    REQUIRE(h.call(349,addr[1])==0 && h.allocate(2*65536)==addr[0]);
}

void heap_mixed_workload_matches_independent_interval_model() {
    HeapGuest h;
    constexpr std::uint32_t base=0x30000000, end=0x30400000, pg=65536;
    struct Interval { std::uint32_t at, size, cookie; };
    std::vector<Interval> live;
    std::uint32_t seed=2026;
    auto random=[&] { seed=1664525u*seed+1013904223u; return seed; };
    for (unsigned k=0; k<512; ++k) {
        if (!live.empty() && (random()>>16)%3==0) {
            const auto idx=(random()>>16)%live.size();
            const auto v=live[idx];
            REQUIRE(h.m.read(v.at,4)==v.cookie && h.call(349,v.at)==0 && !h.m.covers(v.at,v.size));
            live.erase(live.begin()+static_cast<std::ptrdiff_t>(idx));
        } else {
            const bool big=(random()>>16)%4==0;
            const auto stride=big?16*pg:pg;
            const auto size=(1+(random()>>16)%(big?2:6))*stride;
            const auto available=[&](std::uint64_t at) {
                if (at<base || at%stride || at>end-size) return false;
                for (const auto& v : live)
                    if (at<v.at+v.size && v.at<at+size) return false;
                return true;
            };
            bool fits=false;
            for (std::uint32_t a=base;a<=end-size;a+=stride) fits= fits || available(a);
            const auto rc=h.call(348,size,big?0x400:0x200,32);
            REQUIRE(rc==(fits?0:e_nomem));
            if (fits) {
                const auto at=static_cast<std::uint32_t>(h.m.read(32,4));
                REQUIRE(available(at) && h.m.read(at,4)==0 && h.m.read(at+size-4,4)==0);
                h.m.write(at,4,k+1); h.m.write(at+size-4,4,k+1);
                live.push_back({at,size,k+1});
            }
        }
        for (const auto& v : live)
            REQUIRE(h.m.read(v.at,4)==v.cookie && h.m.read(v.at+v.size-4,4)==v.cookie);
    }
}

}

int main() {
    resumes_getpid_and_uses_a_single_budget();
    rejects_unknown_id_without_truncating_it();
    interprets_exit_status_as_signed_low_word();
    preserves_instruction_diagnostic_and_raw_mode();
    sleep_is_resumable_and_never_early();
    zero_max_and_invalid_wait_durations();
    time_outputs_are_u64_be_and_roll_over();
    bad_clock_outputs_do_not_partially_write();
    heap_allocation_alignment_lifetime_and_reuse();
    heap_fails_without_partial_writes_or_truncation();
    heap_checks_each_page_and_all_copy_endpoints();
    heap_fragmentation_and_isolation();
    heap_mixed_workload_matches_independent_interval_model();
    std::cout << "13/13 LV2 cases passed\n";
}

