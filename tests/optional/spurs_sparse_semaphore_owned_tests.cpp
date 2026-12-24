#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <tuple>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U signed_code(std::uint32_t x){return static_cast<U>(static_cast<std::int64_t>(std::bit_cast<std::int32_t>(x)));}
constexpr U einval=signed_code(0x80010002u),esrch=signed_code(0x80010005u),ebusy=signed_code(0x8001000au);
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
using Object=std::tuple<U,U,int,int,U>;
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    U syscall_pc=0,base=0,attr=0,stack=0;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,bool controlled=true,bool count_ops=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters);const auto params=*e.process_parameters;
        CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference()&&proc.enable_main_priority_query()&&proc.enable_spurs_attribute_reference()&&proc.enable_spurs_prefix_reference());
        CHECK(!proc.enable_sparse_owned_semaphores()); // mapping setup must be enabled first
        CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
        CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_tls_ro_lwmutex_attributes());
        CHECK(!proc.enable_sparse_owned_semaphore_count_ops());
        if(enabled)CHECK(proc.enable_sparse_owned_semaphores()&&!proc.enable_sparse_owned_semaphores());
        if(count_ops)CHECK(proc.enable_sparse_owned_semaphore_count_ops()&&!proc.enable_sparse_owned_semaphore_count_ops());
        CHECK(!proc.enable_thread_pair());
        CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
        CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
        CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
        CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append()&&proc.enable_stdout_fstat_owned_stack());
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=params.malloc_pagesize;
        CHECK(m.map_main_stack(params.primary_stacksize));p.gpr[1]=Memory::initial_sp;
        const std::array<std::string_view,1> args{"spurs.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
        CHECK(!proc.enable_sparse_owned_semaphore_count_ops()); // never enable after TLS preparation
        U retired=0;while(p.pc!=0x1ff0a88){std::uint32_t w=0;if(!proc.imports().at_trap(p.pc)&&m.fetch32(p.pc,w)&&w==0x44000002)syscall_pc=p.pc;auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<15000&&r.cpu.reason==Stop::budget);}
        CHECK(retired==14217&&proc.import_calls()==60&&syscall_pc==0x113dc&&p.gpr[3]==0x20000480&&proc.spurs_attribute_reference()&&proc.semaphores().empty()&&proc.tty().size()==206);
        CHECK(m.owned_first_mmapper_range(p.gpr[3],4096)&&m.data_prefix(p.gpr[3],4096,true)==0);
        // Independent, controlled syscall fixture in the open guest's real mapped
        // 4096-byte allocation; not a claim that the original makes these calls.
        base=p.gpr[3];if(!controlled)return;
        stack=m.main_stack_begin()+0x40;attr=stack+0x80;p.gpr[1]=stack;
        CHECK(m.data_prefix(attr,64,true)==64);for(unsigned i=0;i<4096;++i)m.write(base+i,1,0xa5u^(i&0xff));
        for(unsigned i=0;i<64;++i)m.write(attr-16+i,1,0x39u^(i&0xff));
        attributes(2,0x200,0,0,0x73656d3030303030ull);
    }
    void attributes(U protocol,U share,U key,U flags,U name){m.write(attr,4,protocol);m.write(attr+4,4,share);m.write(attr+8,8,key);m.write(attr+16,4,flags);m.write(attr+20,4,0);m.write(attr+24,8,name);}
    std::vector<Object> state()const{std::vector<Object> a;for(auto& x:proc.semaphores())a.emplace_back(x.id,x.protocol,x.value,x.maximum,x.name_be);return a;}
    static constexpr U first_id=0x96000001u;
    void call(U n,U a,U b=0,U c=0,U d=0){p.pc=syscall_pc;p.gpr[11]=n;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;}
    void invoke(Stop reason,U rc,std::optional<std::pair<U,U>> write={}){
        const auto old=p.gpr;const auto old_pc=p.pc;const auto clock=proc.clock_us(),tty=proc.tty().size(),imports=proc.import_calls();const auto quota=m.user_memory_size();
        std::array<U,4096> mapped{};std::array<U,64> stack_guard{};
        for(unsigned i=0;i<mapped.size();++i)mapped[i]=m.read(base+i,1);
        for(unsigned i=0;i<stack_guard.size();++i)stack_guard[i]=m.read(attr-16+i,1);
        auto r=proc.run(p,m,1);if(r.cpu.reason!=reason||r.cpu.retired!=1||r.syscall!=(reason==Stop::budget?0:old[11]))std::cerr<<"syscall "<<old[11]<<" got "<<int(r.cpu.reason)<<" retired="<<r.cpu.retired<<" syscall="<<r.syscall<<" expected "<<int(reason)<<"\n";CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&r.syscall== (reason==Stop::budget?0:old[11]));
        auto expected=old;if(reason==Stop::budget)expected[3]=rc;CHECK(p.gpr==expected&&p.pc==old_pc+4);
        CHECK(proc.clock_us()==clock&&proc.tty().size()==tty&&proc.import_calls()==imports&&proc.semaphore_waiters()==0);
        CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
        if(write){auto [at,val]=*write;for(unsigned i=0;i<4;++i){const auto byte=(val>>(24-8*i))&0xff;if(at+i>=base&&at+i<base+mapped.size())mapped[at+i-base]=byte;else {CHECK(at+i>=attr-16&&at+i<attr-16+stack_guard.size());stack_guard[at+i-attr+16]=byte;}}}
        for(unsigned i=0;i<mapped.size();++i)CHECK(m.read(base+i,1)==mapped[i]);
        for(unsigned i=0;i<stack_guard.size();++i)CHECK(m.read(attr-16+i,1)==stack_guard[i]);
    }
    U create(U out,U init,U maximum,U expected_id){
        auto old=state();call(90,out,attr,init,maximum);invoke(Stop::budget,0,{{out,expected_id}});
        old.emplace_back(expected_id,m.read(attr,4),static_cast<int>(init),static_cast<int>(maximum),m.read(attr+24,8));CHECK(state()==old);return expected_id;
    }
    void destroy(U id){auto old=state();auto it=std::find_if(old.begin(),old.end(),[&](const auto& x){return std::get<0>(x)==id;});CHECK(it!=old.end());*it=old.back();old.pop_back();call(91,id);invoke(Stop::budget,0);CHECK(state()==old);}
    void get(U id,U out,U val){const auto old=state();call(114,id,out);invoke(Stop::budget,0,{{out,val}});CHECK(state()==old);}
    void change(U n,U id,U arg,int delta){auto old=state();auto it=std::find_if(old.begin(),old.end(),[&](const auto& x){return std::get<0>(x)==id;});CHECK(it!=old.end());std::get<2>(*it)+=delta;call(n,id,arg);invoke(Stop::budget,0);CHECK(state()==old);}
    void fail(U n,U a,U b,U c,U d,Stop reason,U rc=0){auto old=state();call(n,a,b,c,d);invoke(reason,rc);CHECK(state()==old);}
};
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b);std::array<U,17> ids{};for(unsigned i=0;i<17;++i){h.attributes(2,0x200,0,0,0x73656d3030303000ull+i);ids[i]=h.create(h.base+4*i,0,1,h.first_id+i);}for(unsigned i=0;i<17;++i){CHECK(h.m.read(h.base+4*i,4)==ids[i]);h.get(ids[i],h.base+0x100+4*i,0);}for(unsigned i=0;i<17;++i)h.destroy(ids[(i*5)%17]);CHECK(h.proc.semaphores().empty());h.attributes(1,0x200,0,0,0x6f74686572000000ull);h.create(h.attr+32,3,7,h.first_id+17);h.get(h.first_id+17,h.attr+36,3);h.destroy(h.first_id+17);++cases;}
    // Recoverable real ABI error at every allocation ordinal; guest explicitly
    // destroys the earlier successful objects, not a fictional atomic SPURS init.
    for(unsigned fail_at=0;fail_at<17;++fail_at){Harness h(b);for(unsigned i=0;i<fail_at;++i)h.create(h.base+4*i,0,1,h.first_id+i);h.fail(90,h.base+4*fail_at,h.attr,2,1,Stop::budget,einval);for(unsigned i=fail_at;i>0;--i)h.destroy(h.first_id+i-1);CHECK(h.proc.semaphores().empty());h.create(h.base,0,1,h.first_id+fail_at);h.destroy(h.first_id+fail_at);++cases;}
    {Harness h(b);h.create(h.base,0,1,h.first_id);h.fail(90,h.base+4,h.attr,0xffffffffu,1,Stop::budget,einval);h.fail(90,h.base+4,h.attr,0,0,Stop::budget,einval);h.attributes(3,0x200,0,0,0);h.fail(90,h.base+4,h.attr,0,1,Stop::budget,einval);h.attributes(2,0x201,0,0,0);h.fail(90,h.base+4,h.attr,0,1,Stop::budget,einval);h.destroy(h.first_id);++cases;}
    {Harness h(b);for(unsigned i=0;i<32;++i)h.create(h.base+4*i,0,1,h.first_id+i);h.fail(90,h.base+128,h.attr,0,1,Stop::model_limit);++cases;}
    {Harness h(b);h.create(h.base,0,1,h.first_id);h.destroy(h.first_id);h.fail(91,h.first_id,0,0,0,Stop::budget,esrch);h.fail(114,h.first_id,h.base+4,0,0,Stop::budget,esrch);h.create(h.base+4,1,1,h.first_id+1);h.get(h.first_id+1,h.base+8,1);++cases;}
    for(unsigned mode=0;mode<10;++mode){Harness h(b);U out=h.base,a=h.attr;switch(mode){case 0:out=0;break;case 1:out=h.base+1;break;case 2:out=0x20100000;break;case 3:out=UINT64_MAX-3;break;case 4:out=h.attr+4;break;case 5:a=h.attr+4;break;case 6:a=h.base;break;case 7:a=UINT64_MAX-7;break;case 8:h.attributes(2,0x100,0,0,0);break;case 9:h.attributes(2,0x200,1,0,0);break;}h.fail(90,out,a,0,1,Stop::model_limit);++cases;}
    for(U n:{U{90},U{91},U{114}}){Harness h(b,false);h.fail(n,h.base,h.attr,0,1,Stop::unhandled_syscall);++cases;}
    for(U n:{U{92},U{93},U{94}}){Harness h(b);h.create(h.base,0,1,h.first_id);h.fail(n,h.first_id,1,0,0,Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.create(h.base,0,1,h.first_id);h.fail(114,h.first_id,0,0,0,Stop::model_limit);++cases;}
    {Harness h(b);h.create(h.base,0,1,h.first_id);h.fail(91,0x100000000ull+h.first_id,0,0,0,Stop::model_limit);++cases;}
    {Harness h(b);for(unsigned i=0;i<17;++i)h.create(h.base+4*i,0,1,h.first_id+i);h.call(3,0);auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.proc.semaphores().empty()&&h.m.user_memory_size().available==33554432u);++cases;}
    {Harness h(b);for(unsigned i=0;i<17;++i)h.create(h.base+4*i,0,1,h.first_id+i);std::optional<U> exit_pc;for(std::size_t i=0;i<h.proc.imports().count();++i){const auto pc=PrxImports::arena+i*PrxImports::stride+8;const auto* imp=h.proc.imports().at_trap(pc);if(imp&&imp->kind()==PrxKind::process_exit){exit_pc=pc;break;}}CHECK(exit_pc);h.p.pc=*exit_pc;h.p.gpr[3]=0;auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.proc.semaphores().empty()&&h.m.user_memory_size().available==33554432u);++cases;}
    for(bool enabled:{false,true}){Harness h(b,enabled,false);const auto a=h.p.gpr[4];CHECK(a==0xd0100b00);const auto regs=h.p.gpr;const auto clock=h.proc.clock_us();const auto quota=h.m.user_memory_size();const auto mutexes=h.proc.lwmutex_queues().size();const std::vector<TtyByte> tty(h.proc.tty().begin(),h.proc.tty().end());std::array<U,4112> instance{};std::array<U,528> attr{};for(unsigned i=0;i<instance.size();++i)instance[i]=h.m.read(h.base-8+i,1);for(unsigned i=0;i<attr.size();++i)attr[i]=h.m.read(a-8+i,1);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.detail==0xaa6269a8&&r.cpu.retired==1&&h.proc.import_calls()==61&&h.p.gpr==regs&&h.proc.semaphores().empty()&&h.proc.lwmutex_queues().size()==mutexes&&h.proc.clock_us()==clock&&std::equal(h.proc.tty().begin(),h.proc.tty().end(),tty.begin(),tty.end(),[](auto x,auto y){return x.channel==y.channel&&x.value==y.value;}));CHECK(h.m.user_memory_size().total==quota.total&&h.m.user_memory_size().available==quota.available);for(unsigned i=0;i<instance.size();++i)CHECK(h.m.read(h.base-8+i,1)==instance[i]);for(unsigned i=0;i<attr.size();++i)CHECK(h.m.read(a-8+i,1)==attr[i]);++cases;}
    {Harness h(b);for(unsigned i=0;i<17;++i)h.create(h.base+4*i,0,1,h.first_id+i);h.call(3,0);const auto records=h.state();const auto quota=h.m.user_memory_size();const auto regs=h.p.gpr;const auto pc=h.p.pc;Ppu foreign_cpu=h.p;Memory foreign_memory(4096);
        std::array<U,4096> mapped{};for(unsigned i=0;i<mapped.size();++i)mapped[i]=h.m.read(h.base+i,1);
        for(unsigned mode=0;mode<3;++mode){Ppu& cpu=mode==1?h.p:foreign_cpu;Memory& mem=mode==0?h.m:foreign_memory;const auto r=h.proc.run(cpu,mem,1);CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==0&&cpu.pc==pc&&cpu.gpr==regs&&h.state()==records&&h.m.user_memory_size().available==quota.available&&h.m.mmapper_mapped());for(unsigned i=0;i<mapped.size();++i)CHECK(h.m.read(h.base+i,1)==mapped[i]);}
        const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.proc.semaphores().empty()&&h.m.user_memory_size().available==33554432u);++cases;}
    {Harness h(b,true,true,true);std::array<U,17> ids{};for(unsigned i=0;i<17;++i)ids[i]=h.create(h.base+4*i,0,1,h.first_id+i);
        for(const auto id:ids){h.fail(93,id,0,0,0,Stop::budget,ebusy);h.change(94,id,1,1);h.fail(94,id,1,0,0,Stop::budget,ebusy);h.change(93,id,0,-1);h.get(id,h.base+0x100,0);}
        for(const auto id:ids){h.destroy(id);}CHECK(h.proc.semaphores().empty());++cases;}
    {Harness h(b,true,true,true);auto id=h.create(h.base,2,INT32_MAX,h.first_id);h.change(94,id,INT32_MAX-2,INT32_MAX-2);h.get(id,h.base+4,INT32_MAX);h.fail(94,id,1,0,0,Stop::budget,ebusy);h.change(93,id,0,-1);h.get(id,h.base+4,INT32_MAX-1);
        for(U bad:{U{0},U{0x80000000u},U{0xffffffffu},UINT64_MAX})h.fail(94,id,bad,0,0,Stop::budget,einval);
        h.fail(94,id,INT32_MAX,0,0,Stop::budget,ebusy);h.destroy(id);
        for(U n:{U{93},U{94}}){h.fail(n,id,1,0,0,Stop::budget,esrch);}++cases;}
    for(U n:{U{92},U{93},U{94}}){Harness h(b,true,true,true);const auto id=h.create(h.base,0,1,h.first_id);h.fail(n,n==92?id:id+0x100000000ull,1,0,0,n==92?Stop::unhandled_syscall:Stop::model_limit);++cases;}
    for(U n:{U{93},U{94}}){Harness h(b,true,true,true);const auto id=h.create(h.base,1,2,h.first_id);h.call(n,id,1);const auto records=h.state();const auto regs=h.p.gpr;const auto pc=h.p.pc;Ppu foreign_cpu=h.p;Memory foreign_memory(4096);
        for(unsigned mode=0;mode<3;++mode){Ppu& cpu=mode==1?h.p:foreign_cpu;Memory& mem=mode==0?h.m:foreign_memory;const auto r=h.proc.run(cpu,mem,1);CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==0&&cpu.pc==pc&&cpu.gpr==regs&&h.state()==records);}
        h.change(n,id,1,n==93?-1:1);h.get(id,h.base+4,n==93?0:2);h.destroy(id);++cases;}
    // Existing strict gates and unchanged original are already covered above; count gate similarly must not synthesize init.
    {Harness h(b,true,false,true);const auto regs=h.p.gpr;const auto q=h.m.user_memory_size();const auto clock=h.proc.clock_us();std::array<U,4640> snapshot{};
        for(unsigned i=0;i<4112;++i){snapshot[i]=h.m.read(h.base-8+i,1);}for(unsigned i=0;i<528;++i){snapshot[4112+i]=h.m.read(regs[4]-8+i,1);}
        const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.detail==0xaa6269a8&&r.cpu.retired==1&&h.proc.import_calls()==61&&h.proc.tty().size()==206&&h.p.gpr==regs&&h.proc.semaphores().empty()&&h.proc.clock_us()==clock&&h.m.user_memory_size().available==q.available);
        for(unsigned i=0;i<4112;++i){CHECK(snapshot[i]==h.m.read(h.base-8+i,1));}for(unsigned i=0;i<528;++i){CHECK(snapshot[4112+i]==h.m.read(regs[4]-8+i,1));}++cases;}
    std::cout<<"Sparse owned single-main semaphore cases="<<cases<<" checks="<<checks<<" PASS; controlled real raw syscall harness; no SPURS instance/blocking waits/wakes\n";
}
