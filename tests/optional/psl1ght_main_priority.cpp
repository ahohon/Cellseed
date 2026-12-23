#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
void put(std::vector<std::uint8_t>& b,U at,U v){for(unsigned i=0;i<4;++i)b[at+i]=static_cast<std::uint8_t>(v>>(24-8*i));}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(std::span<const std::uint8_t> b,bool enable,bool prepare=true)
      :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters);auto params=*e.process_parameters;
        if(enable)CHECK(proc.enable_main_priority_query()&&!proc.enable_main_priority_query()&&!proc.enable_thread_pair());
        CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
        CHECK(m.map_main_stack(params.primary_stacksize));p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[1]=Memory::initial_sp;
        if(prepare)CHECK(proc.prepare_sparse_main_tls(p,m,e));
        p.pc=0x1067c;p.gpr[11]=48;
        std::uint32_t w=0;CHECK(m.fetch32(p.pc,w)&&w==0x44000002);
    }
};
enum Outcome{ok,absent,deny,strict};
void examine(std::span<const std::uint8_t> b,U id,U out,Outcome o,bool enable=true,bool setup=true){
    Harness h(b,enable,setup); h.p.gpr[3]=id;h.p.gpr[4]=out;
    auto& p=h.p;auto& m=h.m;auto& proc=h.proc;
    const auto guard=m.main_stack_begin()+0x10;for(unsigned i=0;i<32;++i)m.write(guard+i,1,0xa0+i);
    const auto watch=(out>=m.main_stack_begin()+4&&out<=Memory::stack_end-8)?out-4:guard;
    std::array<U,12> before{};for(unsigned i=0;i<12;++i)before[i]=m.read(watch+i,1);
    const auto regs=p.gpr;const auto old_pc=p.pc;const auto cr=p.cr,xer=p.xer;const auto clock=proc.clock_us();
    CHECK(proc.run(p,m,0).cpu.reason==Stop::budget && p.gpr==regs && p.pc==old_pc);
    if(enable&&setup){Ppu foreign=p;CHECK(proc.run(foreign,m,1).cpu.reason==Stop::model_limit&&foreign.gpr==regs&&foreign.pc==old_pc);Memory other(1u<<20);CHECK(proc.run(p,other,1).cpu.reason==Stop::model_limit&&p.gpr==regs&&p.pc==old_pc);}
    auto r=proc.run(p,m,1);auto expected=regs;
    if(o==ok)expected[3]=0;else if(o==absent)expected[3]=0xffffffff80010005ull;
    CHECK(r.cpu.reason==(o==ok||o==absent?Stop::budget:o==strict?Stop::unhandled_syscall:Stop::model_limit)&&r.cpu.retired==1&&p.gpr==expected&&p.cr==cr&&p.xer==xer&&p.pc==old_pc+4);
    CHECK(proc.clock_us()==clock&&proc.tty().empty()&&proc.import_calls()==0&&!proc.spu_resource_limits());
    for(unsigned i=0;i<12;++i){U wanted=before[i];if(o==ok&&watch+i>=out&&watch+i<out+4)wanted=(h.e.process_parameters->primary_prio>>(24-8*(watch+i-out)))&0xff;CHECK(m.read(watch+i,1)==wanted);}
    if(o==ok){CHECK(m.read(out,4)==h.e.process_parameters->primary_prio);p.pc=old_pc;p.gpr=regs;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&m.read(out,4)==h.e.process_parameters->primary_prio);}
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> original{std::istreambuf_iterator<char>(in),{}};
    U param=0;const U phoff=read(original,32,8),phsize=read(original,54,2),phnum=read(original,56,2);for(U n=0;n<phnum;++n){const U ph=phoff+n*phsize;if(read(original,ph,4)==0x60000001)param=read(original,ph+8,8);}CHECK(param&&read(original,param,4)==32&&read(original,param+16,4)==1001);
    constexpr U out=0xd0100e24;unsigned cases=0;
    for(U priority:{0u,1u,1001u,3071u}){auto b=original;put(b,param+16,priority);examine(b,1,out,ok);++cases;}
    for(U id:{0ull,2ull,0xffffffffull}){examine(original,id,out,absent);++cases;examine(original,id,0,absent);++cases;}
    for(U addr:std::array<U,7>{0,out+1,0x10000388,0xd0000000,0x100000000ull,UINT64_MAX,Memory::stack_end}){examine(original,1,addr,deny);++cases;}
    examine(original,0x100000001ull,out,deny);++cases;examine(original,1,out,strict,false);++cases;examine(original,1,out,deny,true,false);++cases;
    for(unsigned variant=0;variant<7;++variant){
        Harness h(original,true,false);h.p.pc=h.e.entry;h.p.gpr[2]=h.e.toc;
        auto invalid=h.e;auto& m=invalid.process_parameters;
        switch(variant){case 0:m.reset();break;case 1:m->version=0x330000;break;case 2:m->sdk_version=0;break;case 3:m->primary_prio=3072;break;case 4:m->primary_stacksize=Memory::stack_bytes;break;case 5:m->primary_stacksize=0;break;case 6:m->malloc_pagesize=0;break;}
        const auto regs=h.p.gpr;
        CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,invalid)&&h.p.gpr==regs&&!h.proc.tls_ready()&&!h.m.sparse_initial_tls_active());
        CHECK(h.proc.prepare_sparse_main_tls(h.p,h.m,h.e)&&h.proc.tls_ready());++cases;
    }
    std::cout<<"Main PPU process32 priority query "<<checks<<" checks, "<<cases<<" cases; exact write, unknown ID ESRCH, invalid pointer/metadata/ownership refusal; no scheduler\n";
}
