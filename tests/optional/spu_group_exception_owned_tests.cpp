#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,U count=1,bool complete=true):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_common_event_port_reference());if(enabled)CHECK(proc.enable_spu_group_exception_queue_reference()&&!proc.enable_spu_group_exception_queue_reference());CHECK(proc.enable_spu_group_start_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_tls_ro_lwmutex_attributes());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());CHECK(proc.enable_stdout_fstat_owned_stack());
    const auto err=proc.imports().bind(b,m,true);CHECK(err.empty());
    p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"sputhread.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;
    while(p.pc!=0x10718){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2165&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x100&&p.gpr[4]==0x8d010000&&p.gpr[5]==1&&p.gpr[6]==10&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config);
    if(complete)for(U i=1;i<count;++i){call(172,0xd0100e44,0x04000100,i,0xd0100e20);p.gpr[7]=0xd0100e30;p.gpr[8]=0xd0100dc0;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget);}
    CHECK(proc.spu_group_reference()->initialized_threads==(complete?count:1));
    }
    void call(U number,U a,U b=0,U c=0,U d=0){p.pc=0x10718;p.gpr[11]=number;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;}
    std::array<std::array<std::uint32_t,64>,6> attachments(){std::array<std::array<std::uint32_t,64>,6> r{};unsigned i=0;for(auto& t:proc.spu_thread_references()){if(t)r[i]=t->user_event_connections;++i;}return r;}
    std::array<U,4> refs(){std::array<U,4> r{};unsigned i=0;for(auto& q:proc.owned_event_queues()){if(q)r[i]=q->ports;++i;}return r;}
    void check_context(){for(auto& t:proc.spu_thread_references())if(t){CHECK(t->context&&t->entry==0xd0&&!t->context->pc);for(auto reg:t->context->gpr)for(auto lane:reg)CHECK(!lane);Memory expected(Spu::local_size);auto loaded=load_spu_elf(m.spu_image_backing().first(proc.spu_image_reference()->elf_bytes),expected);CHECK(loaded&&loaded.entry==t->entry);for(unsigned i=0;i<Spu::local_size;++i)CHECK(t->context->local.read(i,1)==expected.read(i,1));}for(auto& q:proc.owned_event_queues())if(q){CHECK(!q->pending&&!q->waiters);for(auto& event:q->storage)for(auto v:event)CHECK(!v);}}
    void run_connection(U number,U tid,U qid,U type,U port,bool valid,Stop failure=Stop::model_limit){if(number==191)call(number,tid,qid,type,port);else call(number,tid,type,port);const auto old=p.gpr;const auto avail=m.user_memory_size().available;auto before=attachments();auto prior=refs();std::array<U,128> guard{};for(unsigned i=0;i<128;++i)guard[i]=m.read(0xd0100dc0+i,1);const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1&&m.user_memory_size().available==avail);auto regs=old;if(valid)regs[3]=0;CHECK(p.gpr==regs);
        if(valid)for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i]&&proc.spu_thread_references()[i]->id==tid){U key=number==191?qid:before[i][port];before[i][port]=number==191?static_cast<std::uint32_t>(qid):0;for(unsigned j=0;j<4;++j)if(proc.owned_event_queues()[j]&&proc.owned_event_queues()[j]->id==key){if(number==191)++prior[j];else --prior[j];}}
        CHECK(attachments()==before&&refs()==prior);for(unsigned i=0;i<128;++i)CHECK(m.read(0xd0100dc0+i,1)==guard[i]);for(auto& q:proc.owned_event_queues())if(q)CHECK(!q->pending&&!q->waiters);}
    void connect(U tid,U qid,U port,bool ok=true){run_connection(191,tid,qid,1,port,ok);}
    void disconnect(U tid,U port,bool ok=true){run_connection(192,tid,0,1,port,ok);}
    U second_queue(U type){m.write(0xd0100e14,4,type);call(128,0xd0100e3c,0xd0100e10,0x4444,16);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget);return m.read(0xd0100e3c,4);}
    static constexpr U out=0xd0100dbf;
    static constexpr U gid=0x04000100, primary_queue=0x8d010000;
    U tid(unsigned n){return proc.spu_thread_references()[n]->id;}
    void common(U number,U group,U queue_or_port,U requested,U dst,bool valid,Stop failure=Stop::model_limit){
        call(number,group,queue_or_port,requested,dst);
        m.write(out-1,1,0xa5);m.write(out,1,0x5a);m.write(out+1,1,0x3c);
        std::array<U,256> guard{};for(unsigned i=0;i<guard.size();++i)guard[i]=m.read(out-128+i,1);
        auto expected=attachments();auto counts=refs();const auto old=p.gpr;const auto avail=m.user_memory_size().available;
        U selected=0;
        if(valid){
            if(number==251){
                // Independent free mask reduction, then low-bit scan.
                auto free=requested;
                for(const auto& row:expected)for(unsigned j=0;j<64;++j)if(row[j])free&=~(U{1}<<j);
                CHECK(free!=0);while(!(free&1)){free>>=1;++selected;}
                for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i])expected[i][selected]=static_cast<std::uint32_t>(queue_or_port);
            }else for(auto& row:expected)row[queue_or_port]=0;
            counts={};for(const auto& row:expected)for(auto id:row)if(id)for(unsigned j=0;j<counts.size();++j)if(proc.owned_event_queues()[j]&&proc.owned_event_queues()[j]->id==id)++counts[j];
        }
        const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1);CHECK(m.user_memory_size().available==avail);
        auto regs=old;if(valid)regs[3]=0;CHECK(p.gpr==regs);
        CHECK(attachments()==expected&&refs()==counts);
        CHECK(m.read(out-1,1)==0xa5&&m.read(out+1,1)==0x3c);
        CHECK(m.read(out,1)==(valid&&number==251?selected:0x5a));
        if(valid&&number==251)guard[128]=selected;
        for(unsigned i=0;i<guard.size();++i)CHECK(m.read(out-128+i,1)==guard[i]);
        for(const auto& q:proc.owned_event_queues())if(q){CHECK(!q->pending&&!q->waiters);for(const auto& event:q->storage)for(auto v:event)CHECK(v==0);}
    }
    void all_connect(U mask,bool valid=true,U queue=primary_queue,U dst=out,U group=gid){common(251,group,queue,mask,dst,valid);}
    void all_disconnect(U port,bool valid=true,U group=gid){common(252,group,port,0,0,valid);}
    std::array<U,4> exception_refs(){std::array<U,4> r{};unsigned i=0;for(auto& q:proc.owned_event_queues()){if(q)r[i]=q->group_exception_refs;++i;}return r;}
    void exception(U n,U group,U queue,U type,bool valid,Stop failure=Stop::model_limit){
        if(n==185)call(n,group,queue,type);else call(n,group,type);
        const auto old=p.gpr;const auto prior=refs();
        const auto avail=m.user_memory_size().available;
        auto links=attachments();auto exceptions=exception_refs();
        auto expected=proc.spu_group_reference()->exception_queue_id;
        std::array<U,256> guard{};for(unsigned i=0;i<guard.size();++i)guard[i]=m.read(out-128+i,1);
        if(valid){expected=n==185?static_cast<std::uint32_t>(queue):0;exceptions={};
            for(unsigned i=0;i<exceptions.size();++i)if(proc.owned_event_queues()[i]&&proc.owned_event_queues()[i]->id==expected)exceptions[i]=1;
        }
        const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1);
        auto regs=old;if(valid)regs[3]=0;CHECK(p.gpr==regs);
        CHECK(proc.spu_group_reference()->exception_queue_id==expected&&exception_refs()==exceptions);
        CHECK(attachments()==links&&refs()==prior&&m.user_memory_size().available==avail);
        for(unsigned i=0;i<guard.size();++i)CHECK(m.read(out-128+i,1)==guard[i]);
        for(const auto& q:proc.owned_event_queues())if(q){CHECK(!q->pending&&!q->waiters);for(const auto& event:q->storage)for(auto v:event)CHECK(v==0);}
    }
    void bind(U queue=primary_queue,bool valid=true,U type=2,U group=gid){exception(185,group,queue,type,valid);}
    void unbind(bool valid=true,U type=2,U group=gid){exception(186,group,0,type,valid);}
};
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.exception(185,h.gid,h.primary_queue,2,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b,false);h.exception(186,h.gid,0,2,false,Stop::unhandled_syscall);++cases;}
    for(U count=1;count<=6;++count){Harness h(b,true,count);
        h.bind();h.check_context();h.all_connect(UINT64_MAX);CHECK(h.refs()[0]==count&&h.exception_refs()[0]==1);
        h.all_disconnect(0);CHECK(!h.refs()[0]&&h.exception_refs()[0]==1);
        h.unbind();h.check_context();
        const auto secondary=h.second_queue(1);h.bind(secondary);h.unbind();
        h.call(129,h.primary_queue,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[0]);
        h.call(129,secondary,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[1]);++cases;}
    {Harness h(b,true,3);h.bind();h.bind(h.primary_queue,false);h.check_context();++cases;}
    {Harness h(b,true,3);const auto secondary=h.second_queue(1);h.bind();h.bind(secondary,false);h.check_context();++cases;}
    {Harness h(b,true,3);h.unbind(false);++cases;}
    {Harness h(b,true,3);h.bind();h.unbind();h.unbind(false);++cases;}
    {Harness h(b,true,6,false);h.bind(h.primary_queue,false);h.check_context();++cases;}
    {Harness h(b,true,3);const auto secondary=h.second_queue(2);h.bind(secondary,false);++cases;}
    for(U group:{U{0},U{0x04000200},U{0x104000100},UINT64_MAX}){Harness h(b,true,2);h.bind(h.primary_queue,false,2,group);++cases;}
    for(U group:{U{0},U{0x04000200},U{0x104000100},UINT64_MAX}){Harness h(b,true,2);h.bind();h.unbind(false,2,group);++cases;}
    for(U q:{U{0},U{0x8d010001},U{0x18d010000},UINT64_MAX}){Harness h(b,true,2);h.bind(q,false);++cases;}
    for(U type:{U{0},U{1},U{3},U{0x100000002},UINT64_MAX}){Harness h(b,true,2);h.bind(h.primary_queue,false,type);++cases;}
    for(U type:{U{0},U{1},U{3},U{0x100000002},UINT64_MAX}){Harness h(b,true,2);h.bind();h.unbind(false,type);++cases;}
    {Harness h(b,true,6);h.bind();h.call(129,h.primary_queue,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.exception_refs()[0]==1);++cases;}
    {Harness h(b,true,6);h.bind();h.call(173,h.gid);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()->started&&h.exception_refs()[0]==1);h.check_context();++cases;}
    {Harness h(b,true,6);h.bind();h.all_connect(1);h.call(171,h.gid);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.spu_group_reference()&&!h.refs()[0]&&!h.exception_refs()[0]);h.call(129,h.primary_queue,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b,true,6);h.bind();h.all_connect(1);h.call(3,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::guest_exit&&!h.proc.spu_group_reference()&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b,true,6);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.exception_refs()[0]);h.bind();++cases;}
    {Harness h(b,true,1);h.bind();h.unbind();h.call(173,h.gid);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.spu_group_reference()->started);h.bind(h.primary_queue,false);++cases;}
    std::cout<<"Owned dormant SPU group EXCEPTION queue cases="<<cases<<" checks="<<checks<<" PASS (modified harness; not original SPURS or exception delivery)\n";
}
