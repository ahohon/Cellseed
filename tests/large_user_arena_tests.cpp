#include "cellseed/lv2.hpp"
#include <array>
#include <algorithm>
#include <vector>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
namespace {
using U=std::uint64_t;
constexpr std::uint64_t M=0x100000, P=0x10000, base=0x30000000;
unsigned checks=0;
void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
void quota(const Memory& m,unsigned total,unsigned free){
    auto s=m.user_memory_size();check(s.total==total&&s.available==free,"quota mismatch");
}
void baseline(){
    Memory m(1u<<25);quota(m,4*M,4*M);
    check(!m.allocate_pages(18*M,M),"default accepted large allocation");
    quota(m,4*M,4*M);
    check(m.allocate_pages(4*M,M)==base,"default full arena");
    m.write(base+4*M-4,4,0x11223344);
    check(!m.enable_large_user_arena()&&!m.enable_large_user_arena(),"expanded live heap");
    check(!m.allocate_pages(P,P)&&!m.covers(base+4*M,1)&&m.read(base+4*M-4,4)==0x11223344,"default limit/atomic failure");
    quota(m,4*M,0);
    check(m.free_pages(base)&&!m.covers(base,1),"default free");quota(m,4*M,4*M);
    Memory stacked(1u<<25);check(stacked.map_main_stack()&&!stacked.enable_large_user_arena(),"late stack expansion");
    quota(stacked,4*M,4*M);
}
void full_large(){
    Memory m(1u<<25);check(m.enable_large_user_arena()&&!m.enable_large_user_arena(),"explicit select");
    quota(m,32*M,32*M);
    check(!m.covers(base,1)&&!m.allocate_pages(33*M,M)&&!m.allocate_pages(UINT64_MAX,M)&&
          !m.allocate_pages(0,M)&&!m.allocate_pages(M,3)&&!m.allocate_pages(M+P,M),"bad allocation");
    quota(m,32*M,32*M);
    const auto a=m.allocate_pages(18*M,M),b=m.allocate_pages(14*M,M);
    check(a==base&&b==base+18*M,"18/14 contiguous aligned allocation");
    quota(m,32*M,0);
    check(m.read(a,4)==0&&m.read(b+14*M-4,4)==0,"fresh full allocation");
    m.write(a+17*M+4,4,0x11223344);m.write(b+13*M+M-4,4,0x55667788);
    check(!m.allocate_pages(P,P)&&!m.free_pages(a+P)&&!m.free_pages(a+255*P)&&!m.free_pages(b+P)&&
          !m.free_pages(base+32*M)&&!m.free_pages(a+1)&&m.read(a+17*M+4,4)==0x11223344,"full/marker failures atomic");
    check(m.covers(a,32*M)&&!m.covers(base+32*M,1)&&!m.covers(base-1,2)&&!m.covers(base+32*M-1,2)&&
          m.data_prefix(base+32*M-2,8,true)==2&&!m.data_prefix(base+32*M,1,false),"large bounds");
    std::uint32_t instruction=123;
    check(!m.fetch32(a+17*M,instruction)&&instruction==123,"large heap NX");
    check(m.map_rsx_device()&&m.allocate_rsx_local(M)&&m.map_rsx_context(),"RSX context");
    for(unsigned i=0;i<32;++i)check(!m.rsx_io_offset(base+i*M),"fresh reverse map sentinel");
    check(m.map_rsx_io(0,a,18*M)==RsxIoResult::ready && m.map_rsx_io(18*M,b,14*M)==RsxIoResult::ready,"full mapping");
    check(m.map_rsx_io(0,a,18*M)==RsxIoResult::ready,"idempotent mapping");
    check(m.read_rsx_io_word(17*M+4)==0x11223344&&m.read_rsx_io_word(32*M-4)==0x55667788&&
          m.rsx_io_offset(a+17*M+4)==17*M+4&&m.rsx_io_offset(b+13*M+M-4)==32*M-4,"high forward reverse");
    check(!m.rsx_io_offset(base+32*M)&&!m.read_rsx_io_word(32*M)&&
          m.rsx_io_pins_allocation(a)&&m.rsx_io_pins_allocation(b)&&!m.free_pages(a)&&!m.free_pages(b),"live pins/bounds");
    check(m.unmap_rsx_io(7*M,2*M)==RsxIoResult::ready &&
          !m.rsx_io_offset(a+7*M)&&!m.rsx_io_offset(a+8*M)&&!m.read_rsx_io_word(7*M)&&!m.read_rsx_io_word(8*M),"selected unmap");
    // First page would be available, second EA conflicts: no partial commit.
    check(m.map_rsx_io(7*M,a+8*M,3*M)==RsxIoResult::conflict &&
          !m.rsx_io_offset(a+8*M)&&!m.read_rsx_io_word(7*M)&&m.rsx_io_offset(a+9*M)==9*M,"atomic reverse conflict");
    check(m.map_rsx_io(7*M,a+7*M,2*M)==RsxIoResult::ready,"restore disjoint pages");
    check(m.map_rsx_io(32*M,a,33*M)==RsxIoResult::invalid&&m.map_rsx_io(0,a+P,M)==RsxIoResult::invalid&&
          m.unmap_rsx_io(0,0)==RsxIoResult::invalid&&m.read_rsx_io_word(17*M+4)==0x11223344,"invalid map controls");
    check(m.unmap_rsx_io(0,32*M)==RsxIoResult::ready&&m.unmap_rsx_io(0,32*M)==RsxIoResult::ready,"unmap all idempotent");
    check(!m.rsx_io_pins_allocation(a)&&!m.rsx_io_pins_allocation(b)&&m.free_pages(a)&&m.free_pages(b),"free exact heads");
    quota(m,32*M,32*M);
    check(m.allocate_pages(32*M,M)==base&&m.read(base+17*M+4,4)==0&&m.read(base+32*M-4,4)==0,"512-page length and zero reuse");
    quota(m,32*M,0);
    check(!m.free_pages(base+511*P)&&m.free_pages(base),"512-page marker free");
    quota(m,32*M,32*M);
    check(m.allocate_pages(32*M,M)==base&&m.map_rsx_io(0,base,32*M)==RsxIoResult::ready,"full range remap");
    m.close_user_pages();quota(m,32*M,32*M);
    check(!m.rsx_io_offset(base)&&!m.read_rsx_io_word(31*M)&&!m.covers(base,1),"teardown");
    check(m.allocate_pages(M,M)==base&&m.map_rsx_io(0,base,M)==RsxIoResult::ready,"teardown reusable");
}
void fragment_alignment(){
    Memory m(1u<<25);check(m.enable_large_user_arena(),"explicit fragment profile");
    check(m.allocate_pages(P,P)==base,"small page");
    const auto a=m.allocate_pages(18*M,M);
    check(a==base+M&&m.allocate_pages(P,P)==base+P,"alignment gap");
    quota(m,32*M,14*M-2*P);
    check(m.map_rsx_device()&&m.allocate_rsx_local(M)&&m.map_rsx_context(),"context");
    check(m.map_rsx_io(0,base,M)==RsxIoResult::invalid&&m.map_rsx_io(0,a,18*M)==RsxIoResult::ready,"mixed 64KiB/1MiB backing");
    check(!m.free_pages(a)&&m.free_pages(base)&&m.free_pages(base+P),"pin only proper allocation");
    check(m.unmap_rsx_io(0,18*M)==RsxIoResult::ready&&m.free_pages(a),"free aligned");
    quota(m,32*M,32*M);
    check(m.allocate_pages(16*M,P)==base&&m.map_rsx_io(0,base,16*M)==RsxIoResult::invalid,
          "64KiB allocation not treated as 1MiB mapping");
}
void syscall_boundary(){
    Memory m(256);check(m.enable_large_user_arena(),"syscall arena profile");
    m.set_image_writable({{32,16}});m.set_image_readable({{32,16}});
    m.write(0,4,0x44000002); Ppu cpu;Lv2Process proc;
    const auto call=[&](unsigned n,U a=0,U b=0,U c=0){
        cpu.pc=0;cpu.gpr[11]=n;cpu.gpr[3]=a;cpu.gpr[4]=b;cpu.gpr[5]=c;
        const auto r=proc.run(cpu,m,1);
        check(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&cpu.pc==4,"syscall retirement");
        return cpu.gpr[3];
    };
    constexpr U enomem=0xffffffff80010004ull,invalid=0xffffffff80010002ull,
        align=0xffffffff80010010ull,fault=0xffffffff8001000dull;
    check(call(352,32)==0&&m.read(32,4)==32*M&&m.read(36,4)==32*M,"initial syscall quota");
    check(call(348,18*M,0x400,40)==0&&m.read(40,4)==base,"actual request result");
    check(call(352,32)==0&&m.read(32,4)==32*M&&m.read(36,4)==14*M,"allocated syscall quota");
    m.write(44,4,0xdeadbeef);
    check(call(348,15*M,0x400,44)==enomem&&m.read(44,4)==0xdeadbeef,"ENOMEM atomic output");
    check(call(348,14*M,0x400,44)==0&&m.read(44,4)==base+18*M,"remaining quota allocation");
    check(call(348,M,0x400,40)==enomem&&m.read(40,4)==base,"full quota atomic output");
    check(call(348,P,0x400,40)==align&&call(348,M,0x600,40)==invalid&&
          call(348,M,0x400,2)==fault&&m.read(40,4)==base,"raw invalid controls");
    check(call(349,base+P)==invalid&&call(349,base)==0&&call(352,32)==0&&m.read(36,4)==18*M,"raw free head");
    check(call(349,base+18*M)==0&&call(352,32)==0&&m.read(36,4)==32*M,"raw full free quota");
}
void interval_model(){
    Memory m(1u<<25);check(m.enable_large_user_arena(),"model arena");
    std::array<bool,512> used{};
    struct Run{unsigned start,count,tag;};std::vector<Run> live;
    std::uint32_t seed=65031;
    const auto random=[&](){seed=seed*1664525u+1013904223u;return seed;};
    for(unsigned step=0;step<640;++step){
        if(!live.empty()&&random()%3==0){
            const auto idx=static_cast<std::size_t>(random())%live.size();const auto run=live[idx];
            const auto addr=base+run.start*P;
            check(m.read(addr,4)==run.tag&&m.free_pages(addr)&&!m.covers(addr,1),"interval free");
            std::fill_n(used.begin()+run.start,run.count,false);live.erase(live.begin()+static_cast<std::ptrdiff_t>(idx));
        }else{
            const unsigned stride=(random()&0x80)?16:1,count=(random()%8+1)*stride;
            unsigned want=512;
            for(unsigned i=0;i+count<=512;i+=stride)
                if(std::none_of(used.begin()+i,used.begin()+i+count,[](bool v){return v;})){want=i;break;}
            const auto got=m.allocate_pages(count*P,stride*P);
            if(want==512)check(got==0,"interval exhaustion");
            else{
                check(got==base+want*P&&m.read(got,4)==0&&m.read(got+count*P-4,4)==0,"interval first fit/zero");
                std::fill_n(used.begin()+want,count,true);m.write(got,4,step+1);live.push_back({want,count,step+1});
            }
        }
        const auto free=std::count(used.begin(),used.end(),false);
        quota(m,32*M,static_cast<unsigned>(free)*P);
        for(const auto& run:live)check(m.read(base+run.start*P,4)==run.tag,"live allocation cookie");
    }
}

}
int main(){try{baseline();full_large();fragment_alignment();syscall_boundary();interval_model();std::cout<<"bounded 32MiB arena: "<<checks<<" checks; default 4MiB exact, 18/14MiB, 512-page length, alignment, failure, high IO maps, reverse conflict, pin/teardown, raw allocation/quota syscall and 640 independent interval steps PASS\n";}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
