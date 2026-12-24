#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <bit>
#include <deque>
using namespace cellseed;using U=std::uint64_t;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,bool shared=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference()&&!proc.enable_owned_event_queue_reference());if(enabled){CHECK(proc.enable_owned_local_event_port_reference()&&!proc.enable_owned_local_event_port_reference());CHECK(proc.enable_owned_event_receive_reference()&&!proc.enable_owned_event_receive_reference());}if(shared)CHECK(proc.enable_spu_thread_reference()&&proc.enable_spu_signal_config_reference()&&proc.enable_spu_user_event_connection_reference()&&proc.enable_spu_group_exception_queue_reference());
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
    while(p.pc!=0x106d0){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2147&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads);
    CHECK(p.gpr[3]==0xd0100e3c&&p.gpr[4]==0xd0100e10&&p.gpr[5]==0x4242&&p.gpr[6]==16);
    }
    static constexpr U out=0xd0100e40, qout=0xd0100e3c, attr=0xd0100e10, dummy=0xd0100dc0;
    static constexpr U esrch=0x80010005u, ebusy=0x8001000au,eisconn=0x80010015u,enotconn=0x80010016u;
    struct Port {U id,name,queue=0;};
    using Event=std::array<U,4>;
    struct Queue {U id,protocol,type,capacity,key;std::deque<Event> events;};
    std::array<std::optional<Port>,8> ports{};
    std::array<std::optional<Queue>,4> queues{};
    U next_port=0x0e010000, next_queue=0x8d010000;
    U pid=1;
    U user_queue=0,exception_queue=0,member_count=0;bool live_group=true;
    void verify(){
        for(unsigned i=0;i<ports.size();++i){
            const auto& expected=ports[i];const auto& seen=proc.owned_local_event_ports()[i];
            CHECK(bool(expected)==bool(seen));if(expected){CHECK(expected->id==seen->id&&expected->name==seen->name&&expected->queue==seen->queue_id);}
        }
        for(unsigned i=0;i<queues.size();++i){
            const auto& expected=queues[i];const auto& seen=proc.owned_event_queues()[i];
            CHECK(bool(expected)==bool(seen));
            if(!expected)continue;
            CHECK(seen->id==expected->id&&seen->type==expected->type&&seen->protocol==expected->protocol&&seen->capacity==expected->capacity&&seen->key==expected->key);
            CHECK(seen->storage.size()==expected->capacity&&seen->pending==expected->events.size()&&!seen->waiters&&seen->ports==(user_queue==expected->id?1u:0u)&&seen->group_exception_refs==(exception_queue==expected->id?1u:0u));
            U links=0;for(auto& port:ports)if(port&&port->queue==expected->id)++links;
            CHECK(seen->local_port_refs==links);
            for(unsigned j=0;j<seen->storage.size();++j){const Event e0=j<expected->events.size()?expected->events[j]:Event{};CHECK(seen->storage[j]==e0);}
        }
    }
    void call(U n,U a=0,U b=0,U c=0,U d=0){
        p.pc=0x106d0;p.gpr[11]=n;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;
    }
    static U sign(U code){return static_cast<U>(static_cast<std::int64_t>(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(code))));}
    void execute(Stop stop=Stop::budget,U code=0,U changed_at=0,U changed_value=0,const std::optional<Event>& event={},U quota_delta=0){
        const auto initial=p.gpr;
        const auto available=m.user_memory_size().available;const auto clock=proc.clock_us(),imports=proc.import_calls();
        auto expected=initial;
        if(stop==Stop::budget){expected[3]=sign(code);if(event)for(unsigned j=0;j<4;++j)expected[j+4]=(*event)[j];}
        std::array<U,192> guard{};constexpr U start=dummy-16;
        for(unsigned i=0;i<guard.size();++i)guard[i]=m.read(start+i,1);
        if(changed_at){CHECK(changed_at>=start&&changed_at+4<=start+guard.size());for(unsigned i=0;i<4;++i)guard[changed_at-start+i]=(changed_value>>(8*(3-i)))&255u;}
        const auto r=proc.run(p,m,1);
        CHECK(r.cpu.reason==stop&&r.cpu.retired==1&&p.gpr==expected);
        CHECK(proc.clock_us()==clock&&proc.import_calls()==imports&&m.user_memory_size().available==available+quota_delta);
        for(unsigned i=0;i<guard.size();++i)CHECK(m.read(start+i,1)==guard[i]);
        CHECK(proc.spu_image_reference()&&bool(proc.spu_group_reference())==live_group);if(live_group)CHECK(proc.spu_group_reference()->initialized_threads==member_count&&proc.spu_group_reference()->exception_queue_id==exception_queue);
        verify();
    }
    Queue& q(U id){for(auto& item:queues)if(item&&item->id==id)return *item;std::abort();}
    Port& port(U id){for(auto& item:ports)if(item&&item->id==id)return *item;std::abort();}
    U create_queue(U cap,U protocol=1,U type=1,U key=0){
        m.write(attr,4,protocol);m.write(attr+4,4,type);
        call(128,qout,attr,key,cap);
        const U id=next_queue++;for(auto& slot:queues)if(!slot){slot=Queue{id,protocol,type,cap,key,{}};execute(Stop::budget,0,qout,id);return id;}
        std::abort();
    }
    U create_port(U name){
        call(134,out,1,name);const U id=next_port++;for(auto& slot:ports)if(!slot){slot=Port{id,name,0};execute(Stop::budget,0,out,id);return id;}std::abort();
    }
    void destroy_port(U id,U rc=0){call(135,id);if(!rc){for(auto& slot:ports)if(slot&&slot->id==id){slot.reset();break;}}execute(Stop::budget,rc);}
    void connect(U id,U queue,U rc=0){call(136,id,queue);if(!rc)port(id).queue=queue;execute(Stop::budget,rc);}
    void disconnect(U id,U rc=0){call(137,id);if(!rc)port(id).queue=0;execute(Stop::budget,rc);}
    void send(U id,U x,U y,U z,U rc=0){
        call(138,id,x,y,z);
        if(!rc){const auto& p0=port(id);auto& q0=q(p0.queue);CHECK(q0.events.size()<q0.capacity);q0.events.push_back({p0.name?p0.name:((pid<<32)|id),x,y,z});}
        execute(Stop::budget,rc);
    }
    void receive(U queue){call(130,queue,dummy,0);auto& expected=q(queue);CHECK(!expected.events.empty());const auto ev=expected.events.front();expected.events.pop_front();execute(Stop::budget,0,0,0,ev);}
    void complete_original_members(){
        U retired=0;
        while(p.pc!=0x10718){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;if(r.cpu.reason!=Stop::budget)std::cerr<<"member stop pc "<<std::hex<<r.cpu.pc<<" r3 "<<p.gpr[3]<<" r11 "<<p.gpr[11]<<" detail "<<r.cpu.detail<<std::dec<<" reason "<<static_cast<int>(r.cpu.reason)<<" retired "<<retired<<"\n";CHECK(retired<1000&&r.cpu.reason==Stop::budget);}
        CHECK(retired==17&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_thread_references()[0]&&proc.spu_thread_references()[0]->id==0x100);
        member_count=1;verify();
    }
    void destroy_queue(U id){call(129,id,0);for(auto& slot:queues)if(slot&&slot->id==id){slot.reset();break;}execute();}
};
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;U received=0,full=0;
    for(U n:{130u,134u,135u,136u,137u,138u,140u}){Harness h(b,false);h.call(n,h.out,1,0);h.execute(Stop::unhandled_syscall);++cases;}
    for(U protocol:{1u,2u})for(U cap:{1u,2u,16u,42u,127u}){
        Harness h(b);const auto queue=h.create_queue(cap,protocol);
        h.call(1);h.execute(Stop::budget,h.pid); // process ID is the actual guest syscall result
        const auto named=h.create_port(0xfedcba9876543210ULL),anonymous=h.create_port(0);
        h.connect(named,queue);h.connect(anonymous,queue);
        for(U i=0;i<cap;++i)h.send(i&1?anonymous:named,i,UINT64_MAX-i,0x0ff0000000000000ULL+i);
        h.send(named,0x22,0x33,0x44,Harness::ebusy);++full;
        h.receive(queue);++received;
        h.send(anonymous,0,0,UINT64_MAX); // append after the new free slot
        // Disconnect/destroy must preserve already enqueued data.
        h.disconnect(named);h.destroy_port(named);h.disconnect(anonymous);h.destroy_port(anonymous);
        for(U i=0;i<cap;++i){h.receive(queue);++received;}
        h.destroy_queue(queue);++cases;
    }
    {Harness h(b);const auto q0=h.create_queue(2,1,1,0x1234),q1=h.create_queue(2,2,1,0x1235);
        const auto p0=h.create_port(0),p1=h.create_port(0);
        h.send(p0,0,0,0,Harness::enotconn);h.disconnect(p0,Harness::enotconn);
        h.connect(p0,q0);h.connect(p0,q0,Harness::eisconn);h.connect(p0,q1,Harness::eisconn);
        h.destroy_port(p0,Harness::eisconn);
        h.send(p0,1,2,3);h.disconnect(p0);h.connect(p0,q1);h.connect(p1,q1);
        h.send(p0,4,5,6);h.send(p1,7,8,9);
        h.receive(q0);h.receive(q1);h.receive(q1);received+=3;
        h.disconnect(p0);h.destroy_port(p0);h.disconnect(p1);h.destroy_port(p1);h.destroy_queue(q1);h.destroy_queue(q0);++cases;
    }
    {Harness h(b);const auto q=h.create_queue(1);std::array<U,8> ids{};
        for(U& id:ids){id=h.create_port(0);h.connect(id,q);}
        for(U id:ids){h.send(id,id,0,0);h.receive(q);++received;}
        for(U id:ids){h.disconnect(id);h.destroy_port(id);}
        h.destroy_queue(q);++cases;
    }
    {Harness h(b,true,true);const auto queue=h.create_queue(16,h.m.read(h.attr,4),1,0x4242);h.complete_original_members();
        const auto port=h.create_port(0x1020304050607080ULL);
        h.connect(port,queue);h.call(191,0x100,queue,1,7);h.user_queue=queue;h.execute();
        h.call(185,0x04000100,queue,2);h.exception_queue=queue;h.execute();
        h.send(port,0x111,0x222,0x333);h.receive(queue);++received;
        // Real group destruction releases only group and SPU USER links.
        h.call(171,0x04000100);h.live_group=false;h.user_queue=h.exception_queue=0;h.execute(Stop::budget,0,0,0,{},Spu::local_size);
        h.send(port,4,5,6);h.receive(queue);++received;
        h.disconnect(port);h.destroy_port(port);h.destroy_queue(queue);++cases;
    }
    {Harness h(b);for(unsigned i=0;i<256;++i){const auto id=h.create_port(i);h.destroy_port(id);h.destroy_port(id,Harness::esrch);}
        h.call(134,h.out,1,0);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);for(unsigned i=0;i<8;++i)h.create_port(i);
        h.call(134,h.out,1,0);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(2);const auto p0=h.create_port(1);
        h.connect(p0,q);h.call(129,q);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(2);const auto p0=h.create_port(1);
        h.connect(p0,q);h.send(p0,1,2,3);h.disconnect(p0);h.destroy_port(p0);h.call(129,q);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(2,1,2);const auto p0=h.create_port(1);
        h.call(136,p0,q);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(1);
        h.call(130,q,h.dummy,0);h.execute(Stop::model_limit);++cases;}
    for(U ptr:{U{0},Harness::out+1,U{0x10000000},U{0x20000000},U{Memory::stack_end},U{0x1d0100e40},UINT64_MAX}){Harness h(b);h.call(134,ptr,1,0);h.execute(Stop::model_limit);++cases;}
    for(U type:{U{0},U{2},U{3},U{0x100000001},UINT64_MAX}){Harness h(b);h.call(134,h.out,type,0);h.execute(Stop::model_limit);++cases;}
    for(U n:{135u,136u,137u,138u}){Harness h(b);const auto q=h.create_queue(1);h.call(n,0x0e010000,q);h.execute(Stop::budget,Harness::esrch);++cases;}
    for(U n:{135u,136u,137u,138u}){Harness h(b);const auto q=h.create_queue(1);const auto p0=h.create_port(1);h.call(n,0x100000000ULL|p0,q);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(1);const auto p0=h.create_port(1);
        h.connect(p0,q+1,Harness::esrch);h.call(136,p0,0x100000000ULL|q);h.execute(Stop::model_limit);++cases;}
    for(U out:{U{0},Harness::dummy+1,U{Memory::stack_end-16},U{0x20000000}}){
        Harness h(b);const auto q=h.create_queue(1);const auto p0=h.create_port(1);
        h.connect(p0,q);h.send(p0,1,2,3);h.call(130,q,out,0);h.execute(Stop::model_limit);++cases;}
    {Harness h(b);const auto q=h.create_queue(1);const auto p0=h.create_port(1);h.connect(p0,q);h.call(138,p0,1,2,3);
        auto foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit);h.verify();
        h.send(p0,1,2,3);h.receive(q);++received;++cases;}
    {Harness h(b);const auto q=h.create_queue(1);const auto p0=h.create_port(0);h.connect(p0,q);h.send(p0,1,2,3);
        h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0);
        CHECK(!h.proc.spu_group_reference()&&!h.proc.spu_image_reference());for(const auto& port:h.proc.owned_local_event_ports())CHECK(!port);for(const auto& queue:h.proc.owned_event_queues())CHECK(!queue);++cases;}
    std::cout<<"Owned local PPU event port cases="<<cases<<" checks="<<checks<<" exact FIFO receives="<<received<<" full-queue EBUSY="<<full<<" PASS (modified public startup harness)\n";
}
