#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
int main(int argc,char** argv){
    CHECK(argc==4);const bool synthetic_option=std::string_view(argv[3])=="teardown-sync-option";const bool sync_enabled=synthetic_option||std::string_view(argv[3])=="teardown-sync-zero";const bool teardown=sync_enabled||std::string_view(argv[3])=="teardown";const bool cleanup=teardown||std::string_view(argv[3])=="cleanup";const bool join=cleanup||std::string_view(argv[3])=="join";const bool receive=join||std::string_view(argv[3])=="receive";const bool exit=receive||std::string_view(argv[3])=="exit";const bool mailbox=exit||std::string_view(argv[3])=="mailbox";const bool signal=mailbox||std::string_view(argv[3])=="signal";const bool start=signal||std::string_view(argv[3])=="start";const bool connection=start||std::string_view(argv[3])=="connection";const bool config=connection||std::string_view(argv[3])=="config";const bool thread=config||std::string_view(argv[3])=="thread";const bool queue=thread||std::string_view(argv[3])=="queue";const bool group=queue||std::string_view(argv[3])=="group";const bool image=group||std::string_view(argv[3])=="image";const bool prefix=argc>=3&&std::string_view(argv[2])=="--spu-limits-prefix";const bool attribute=prefix||(argc>=3&&std::string_view(argv[2])=="--spu-limits-attribute");const bool priority=attribute||(argc>=3&&std::string_view(argv[2])=="--spu-limits-priority");const bool lbzx=priority||(argc>=3&&std::string_view(argv[2])=="--spu-limits-lbzx");const bool fstat=lbzx||(argc>=3&&std::string_view(argv[2])=="--spu-limits-fstat");const bool ro=fstat||(argc>=3&&std::string_view(argv[2])=="--spu-limits-tls-ro");const bool limits=ro||(argc>=3&&std::string_view(argv[2])=="--spu-limits");std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true,false,true,argc>=3});
    if(!e){std::cerr<<"loader failure: "<<e.error<<"\n";return 1;}CHECK(e.tls&&!e.process_parameters);std::cout<<"No process parameter record; explicit 1MiB page / standard stack reference launch profile\n";
    //std::cout<<"record version=0x"<<std::hex<<params.version<<" sdk=0x"<<params.sdk_version<<std::dec<<" prio="<<params.primary_prio<<" stack="<<Memory::stack_bytes<<" page="<<0x100000<<"\n";
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);if(limits)CHECK(proc.enable_spu_resource_limits_reference());if(image)CHECK(proc.enable_spu_image_reference()&&!proc.enable_spu_image_reference());if(group)CHECK(proc.enable_spu_group_reference()&&!proc.enable_spu_group_reference());if(queue)CHECK(proc.enable_owned_event_queue_reference()&&!proc.enable_owned_event_queue_reference());if(thread)CHECK(proc.enable_spu_thread_reference()&&!proc.enable_spu_thread_reference());if(config)CHECK(proc.enable_spu_signal_config_reference()&&!proc.enable_spu_signal_config_reference());if(connection)CHECK(proc.enable_spu_user_event_connection_reference()&&!proc.enable_spu_user_event_connection_reference());if(start)CHECK(proc.enable_spu_group_start_reference()&&!proc.enable_spu_group_start_reference());if(start)CHECK(proc.enable_spu_group_start_arguments_reference()&&!proc.enable_spu_group_start_arguments_reference());if(signal)CHECK(proc.enable_spu_signal_wait_reference()&&!proc.enable_spu_signal_wait_reference());if(sync_enabled)CHECK(proc.enable_spu_group_decrementer_sync_reference()&&!proc.enable_spu_group_decrementer_sync_reference());if(mailbox)CHECK(proc.enable_spu_user_event_mailbox_reference()&&!proc.enable_spu_user_event_mailbox_reference());if(exit)CHECK(proc.enable_spu_thread_exit_reference()&&!proc.enable_spu_thread_exit_reference());if(receive)CHECK(proc.enable_owned_event_receive_reference()&&!proc.enable_owned_event_receive_reference());if(join)CHECK(proc.enable_spu_group_join_reference()&&!proc.enable_spu_group_join_reference());if(cleanup)CHECK(proc.enable_joined_spu_cleanup_reference()&&!proc.enable_joined_spu_cleanup_reference());if(priority)CHECK(proc.enable_main_priority_query());if(attribute)CHECK(proc.enable_spurs_attribute_reference());if(prefix)CHECK(proc.enable_spurs_prefix_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());if(ro)CHECK(proc.enable_tls_ro_lwmutex_attributes());if(teardown)CHECK(proc.enable_mmapper_teardown_reference()&&!proc.enable_mmapper_teardown_reference());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());if(fstat)CHECK(proc.enable_stdout_fstat_owned_stack());
    const auto err=proc.imports().bind(b,m,true);if(!err.empty()){std::cerr<<"bind failure: "<<err<<"\n";return 1;}
    Ppu p;auto owner=sync_enabled?std::make_shared<TimebaseReference>(0x1fffffffcull):nullptr;if(owner)CHECK(p.enable_timebase_reference(owner));p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"sputhread.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;Lv2Result r{};std::unique_ptr<Spu> independent_running;std::unique_ptr<MfcChannels> independent_channels;bool independently_waiting=false,observed_wait=false,observed_write=false,observed_read=false,observed_event=false,observed_ack=false,observed_exit=false,observed_receive=false,observed_wrapper=false,observed_join=false,observed_disconnect=false,observed_destroy=false,observed_image_close=false;bool injected=false;U spu_retired=0; unsigned clgt_count=0,xs_count=0,br_count=0;
    for(unsigned j=0;j<100000;++j){
        std::uint32_t w=0;const auto* imp=proc.imports().at_trap(p.pc);const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(imp||syscall){std::cout<<"NATURAL "<<(imp?"import ":"syscall ");if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::dec<<p.gpr[11]<<std::hex;
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";}
        const bool observed=imp&&imp->nid==0xebe5f72f;const bool group_call=syscall&&p.gpr[11]==170;const bool queue_call=syscall&&p.gpr[11]==128;const bool thread_call=syscall&&p.gpr[11]==172;const bool config_call=syscall&&p.gpr[11]==187;const bool connect_call=syscall&&p.gpr[11]==191;const bool start_call=syscall&&p.gpr[11]==173;const bool signal_call=syscall&&p.gpr[11]==184;const bool receive_call=syscall&&p.gpr[11]==130;const bool join_call=syscall&&p.gpr[11]==178;const bool disconnect_call=syscall&&p.gpr[11]==192;const bool destroy_call=syscall&&p.gpr[11]==171;const bool image_close_call=imp&&imp->nid==0xe0da8efd;
        std::array<U,32> before{};const auto out=p.gpr[3];const auto src=p.gpr[4];const auto quota=m.user_memory_size();const auto regs=p.gpr;
        if(observed){CHECK(out==0xd0100e20&&src==0x10000040&&p.gpr[5]==0&&retired==2128);for(unsigned i=0;i<32;++i)before[i]=m.read(out-8+i,1);}
        std::array<U,28> group_guard{};const auto attr=p.gpr[6];std::array<U,16> attr_before{};
        if(group_call){CHECK(out==0xd0100e40&&p.gpr[4]==1&&p.gpr[5]==100&&attr==0xd0100e00&&retired==2141);for(unsigned i=0;i<28;++i)group_guard[i]=m.read(out-8+i,1);for(unsigned i=0;i<16;++i)attr_before[i]=m.read(attr+i,1);}
        std::array<U,28> queue_guard{};std::array<U,16> queue_attr{};const auto qa=p.gpr[4];
        if(queue_call){CHECK(out==0xd0100e3c&&qa==0xd0100e10&&p.gpr[5]==0x4242&&p.gpr[6]==16&&retired==2147);for(unsigned i=0;i<28;++i)queue_guard[i]=m.read(out-8+i,1);for(unsigned i=0;i<16;++i)queue_attr[i]=m.read(qa+i,1);}
        std::array<U,28> thread_guard{};std::array<U,60> thread_input{};const auto ti=p.gpr[6],ta=p.gpr[7],tg=p.gpr[8];
        if(thread_call){if(synthetic_option){m.write(ta+8,4,2);std::cout<<"SYNTHETIC independent option2 probe: owned stack attr changed from original zero before raw172; not unchanged original run\n";}CHECK(out==0xd0100e44&&p.gpr[4]==0x04000100&&!p.gpr[5]&&ti==0xd0100e20&&ta==0xd0100e30&&tg==0xd0100dc0&&retired==2155);for(unsigned i=0;i<28;++i)thread_guard[i]=m.read(out-8+i,1);for(unsigned i=0;i<16;++i)thread_input[i]=m.read(ti+i,1);for(unsigned i=0;i<12;++i)thread_input[16+i]=m.read(ta+i,1);for(unsigned i=0;i<32;++i)thread_input[28+i]=m.read(tg+i,1);}
        std::unique_ptr<Memory> config_before;const Spu* context_before=nullptr;
        if(config_call){CHECK(out==0x100&&p.gpr[4]==0&&retired==2159&&proc.spu_thread_references()[0]);const auto& t=*proc.spu_thread_references()[0];CHECK(!t.signal_config);context_before=t.context.get();config_before=std::make_unique<Memory>(Spu::local_size);for(unsigned i=0;i<Spu::local_size;++i)config_before->write(i,1,context_before->local.read(i,1));}
        std::unique_ptr<Memory> connect_before;const Spu* connect_context=nullptr;
        if(connect_call){CHECK(out==0x100&&p.gpr[4]==0x8d010000&&p.gpr[5]==1&&p.gpr[6]==10&&retired==2165);const auto& t=*proc.spu_thread_references()[0];CHECK(!t.user_event_connections[10]);connect_context=t.context.get();connect_before=std::make_unique<Memory>(Spu::local_size);for(unsigned i=0;i<Spu::local_size;++i)connect_before->write(i,1,connect_context->local.read(i,1));}
        std::optional<Result> expected_step;std::optional<Spu::Quad> rotmai_source; std::optional<Spu::Quad> core_expected; unsigned core_rt=0; U core_pc=0; std::optional<U> branch_target;
        if(start_call){CHECK(out==0x04000100&&retired==4469&&proc.spu_thread_references()[0]&&proc.spu_thread_references()[0]->context);if(start){independent_running=std::make_unique<Spu>(*proc.spu_thread_references()[0]->context);independent_running->gpr[1]={0x3fff0,0,0,0};independent_running->pc=0xd0;CHECK(independent_running->local.read(0xd0,4)==0x23816206);if(mailbox)independent_channels=std::make_unique<MfcChannels>(m,*independent_running,SignalUserEventMailboxProfile{0});else if(signal)independent_channels=std::make_unique<MfcChannels>(m,*independent_running,SignalNotificationProfile{0});}}
        else if(start && independent_running&&!observed_exit){if(independent_running->pc==0x1c8)rotmai_source=independent_running->gpr[6];if(!independently_waiting||independent_channels->signal_count(0)==1u){
            const auto before_pc=independent_running->pc;
            if(before_pc==0x34c){
                const auto op=independent_running->local.read(before_pc,4);
                const auto rt=op&127;CHECK(op==0x23000507&&rt==7&&spu_retired>=158);
                const auto val=independent_running->gpr[rt][0];const auto imm=(op>>7)&65535;
                const int d=imm<32768?int(imm)*4:(int(imm)-65536)*4;
                auto target=(std::int64_t(before_pc)+(val%65536?d:4))%262144;
                branch_target=U((target+262144)%262144);++br_count;
                std::cout<<"NATURAL BRHNZ PC34c r7 preferred word=0x"<<std::hex<<val<<" target=0x"<<*branch_target<<std::dec<<"\n";
            }
            if(before_pc==0x330 || before_pc==0x33c){
                const auto op=independent_running->local.read(before_pc,4);
                const auto& src=independent_running->gpr[(op>>7)&127];
                core_expected=Spu::Quad{};core_pc=before_pc;core_rt=op&127;
                if(before_pc==0x330){CHECK(op==0x5e0fc183&&spu_retired==151&&independent_running->gpr[4][0]==33&&independent_running->gpr[5][0]==55);++clgt_count;}
                else {CHECK(op>>21==0x2b6u);++xs_count;}
                for(unsigned lane=0;lane<4;++lane){
                    std::uint32_t val=0;
                    if(before_pc==0x330){for(unsigned sh:{24u,16u,8u,0u})val|=((src[lane]>>sh)&255)>63?255u<<sh:0u;}
                    else for(unsigned sh:{16u,0u}){const auto b=(src[lane]>>sh)&255;int sign=b<128?int(b):int(b)-256;val|=(std::uint32_t(sign)&65535u)<<sh;}
                    (*core_expected)[lane]=val;
                }
            }
            expected_step=independent_channels?independent_channels->run(1):independent_running->step();spu_retired+=expected_step->retired;
            if(independent_channels&&expected_step->reason==Stop::budget&&expected_step->retired==1){expected_step->reason=Stop::running;expected_step->pc=before_pc;independently_waiting=false;}
            if(independent_channels&&expected_step->reason==Stop::channel_wait)independently_waiting=true;
        }}
        if(signal_call){CHECK(signal&&out==0x100&&p.gpr[4]==0&&p.gpr[5]==11&&observed_wait&&proc.running_spu_references()[0]->signal_wait&&proc.running_spu_references()[0]->signal_channels->signal_count(0)==0u);}
        std::array<U,48> receive_guard{};const auto dummy=p.gpr[4];
        if(receive_call){CHECK(out==0x8d010000&&dummy==0xd0100de0&&p.gpr[5]==0&&retired==6295&&proc.owned_event_queues()[0]->pending==1&&proc.spu_group_reference()->completed);for(unsigned i=0;i<48;++i)receive_guard[i]=m.read(dummy-8+i,1);}
        if(receive&&p.pc==0x1078c&&observed_receive){CHECK(m.read(0xd0100de0,8)==0xffffffff53505501ull&&m.read(0xd0100de8,8)==0x100&&m.read(0xd0100df0,8)==0x0000000a00000021ull&&m.read(0xd0100df8,8)==55);observed_wrapper=true;std::cout<<"NATURAL original PPU wrapper's four std stores materialized exact 32-byte event in guest stack\n";}
        std::array<U,24> join_guard{};const auto cause=p.gpr[4],status=p.gpr[5];
        if(join_call){CHECK(out==0x04000100&&cause==0xd0100e4c&&status==0xd0100e48&&retired==8292&&proc.spu_group_reference()->completed&&proc.spu_group_reference()->exited_threads==1&&proc.running_spu_references()[0]->thread_exit_status==0u);for(unsigned i=0;i<24;++i)join_guard[i]=m.read(status-8+i,1);}
        const Spu* joined_context=nullptr;
        if(disconnect_call){CHECK(out==0x100&&p.gpr[4]==1&&p.gpr[5]==10&&retired==8297&&proc.spu_group_reference()->joined&&proc.running_spu_references()[0]->thread_exit_status==0u&&proc.owned_event_queues()[0]->ports==1);joined_context=proc.running_spu_references()[0]->context.get();}
        if(destroy_call){CHECK(out==0x04000100&&observed_disconnect&&proc.spu_group_reference()->joined&&proc.running_spu_references()[0]->thread_exit_status==0u&&m.spu_group_context_backing().size()==262144&&m.spu_image_backing().size()==65536&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->ports);}
        if(image_close_call){CHECK(out==0xd0100e20&&observed_destroy&&!proc.spu_group_reference()&&proc.spu_image_reference()&&m.spu_image_backing().size()==65536);}
        if(imp&&imp->nid==0x4643ba6e&&p.gpr[3]==0x20000000){std::cout<<"MAPPER inspect, object id/size="<<proc.mmapper_memory_object()->id<<" "<<proc.mmapper_memory_object()->size<<" reservation="<<proc.mmapper_address_reservation()->base<<" avail="<<m.user_memory_size().available<<" queues="<<proc.lwmutex_queues().size()<<"\n";for(auto q:proc.lwmutex_queues())std::cout<<"queue "<<std::hex<<q.control<<" "<<q.id<<" owner/wait="<<m.read(q.control,8)<<" flags="<<m.read(q.control+8,4)<<" depth="<<m.read(q.control+12,4)<<" live id="<<m.read(q.control+16,4)<<std::dec<<"\n";} if(synthetic_option&&observed_wait&&!injected){CHECK(owner->advance_to(0x200000000ull));injected=true;std::cout<<"SYNTHETIC shared TB underflow while actual SNR wait: mask is zero, no fake SNR or event wake\n";} const auto mapper_output=imp&&imp->nid==0x4643ba6e?m.read(p.gpr[4],4):0; r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(teardown&&imp&&imp->nid==0x4643ba6e&&regs[3]==0x20000000){CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!m.mmapper_mapped()&&!m.covers(0x20000000,1)&&m.mmapper_backing_size()==1048576&&m.user_memory_size().available==quota.available&&m.read(regs[4],4)==0x08000001&&proc.mmapper_address_reservation());std::cout<<"NATURAL actual unmap detaches virtual address; physical handle0x08000001 remains and quota unchanged\n";}
        if(teardown&&imp&&imp->nid==0x409ad939&&quota.available==32505856){CHECK(regs[3]==0x8000001&&r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!m.mmapper_mapped()&&m.mmapper_backing_size()==0&&m.user_memory_size().available==quota.available+1048576&&!proc.mmapper_memory_object()&&proc.mmapper_address_reservation());std::cout<<"NATURAL actual detached physical handle freed; 1MiB quota recovered, VA reservation remains\n";}
        if(teardown&&imp&&imp->nid==0x4643ba6e&&!regs[3]){CHECK(r.cpu.reason==Stop::budget&&std::uint32_t(p.gpr[3])==0x80010002u&&m.read(regs[4],4)==mapper_output&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&m.user_memory_size().available==quota.available);std::cout<<"NATURAL SDK sentinel zero-base unmap fails EINVAL, output word unchanged\n";}
        if(teardown&&imp&&imp->nid==0x409ad939&&quota.available==33554432){CHECK(r.cpu.reason==Stop::budget&&regs[3]==0x8000001&&std::uint32_t(p.gpr[3])==0x80010005u&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&m.user_memory_size().available==quota.available);std::cout<<"NATURAL SDK stale physical ID fails ESRCH, no second quota release\n";}
        if(teardown&&syscall&&regs[11]==331){CHECK(regs[3]==0x20000000&&r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.mmapper_address_reservation()&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&!m.covers(0x20000000,1)&&m.user_memory_size().available==quota.available&&quota.available==33554432);std::cout<<"NATURAL actual raw331 releases empty 256MiB VA reservation, quota already fully recovered\n";}
        if(disconnect_call&&cleanup){CHECK(r.cpu.reason==Stop::budget&&proc.running_spu_references()[0]->context.get()==joined_context&&proc.running_spu_references()[0]->retired==174&&proc.running_spu_references()[0]->thread_exit_status==0u&&!proc.spu_thread_references()[0]->user_event_connections[10]&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->ports&&!proc.owned_event_queues()[0]->pending&&m.user_memory_size().available==quota.available&&m.spu_image_backing().size()==65536&&m.spu_group_context_backing().size()==262144);observed_disconnect=true;std::cout<<"NATURAL joined thread0x100 detaches actual user port10; thread context/image/group reservation preserved, queue refcount0\n";}
        if(destroy_call&&cleanup){CHECK(r.cpu.reason==Stop::budget&&!proc.spu_group_reference()&&!proc.running_spu_references()[0]&&!proc.spu_thread_references()[0]&&m.spu_group_context_backing().empty()&&m.spu_image_backing().size()==65536&&proc.spu_image_reference()&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->ports&&m.user_memory_size().available==quota.available+262144);observed_destroy=true;std::cout<<"NATURAL joined group destroy releases actual dormant/active thread and 262144-byte group quota; image and queue remain owned\n";}
        if(image_close_call&&cleanup){CHECK(r.cpu.reason==Stop::budget&&observed_destroy&&!proc.spu_image_reference()&&m.spu_image_backing().empty()&&proc.owned_event_queues()[0]&&m.user_memory_size().available==quota.available+65536);observed_image_close=true;std::cout<<"NATURAL actual image close releases remaining 65536-byte image quota; queue still owned\n";}
        if(join_call&&join){CHECK(r.cpu.reason==Stop::budget&&proc.spu_group_reference()->joined&&m.read(cause,4)==2&&m.read(status,4)==0&&proc.running_spu_references()[0]->retired==174);auto expected=regs;expected[3]=0;expected[4]=2;expected[5]=0;CHECK(p.gpr==expected);for(unsigned i=0;i<24;++i)if(i<8||i>=16)CHECK(m.read(status-8+i,1)==join_guard[i]);observed_join=true;std::cout<<"NATURAL genuine completed-group join: cause2 ALL_THREADS_EXIT, group status0, actual member status0, adjacent BE32 outputs exact; no fake waiter or cleanup\n";}
        if(receive_call&&receive){CHECK(r.cpu.reason==Stop::budget&&!proc.owned_event_queues()[0]->pending);auto expected=regs;expected[3]=0;expected[4]=0xffffffff53505501ull;expected[5]=0x100;expected[6]=0x0000000a00000021ull;expected[7]=55;CHECK(p.gpr==expected);for(unsigned i=0;i<48;++i)CHECK(m.read(dummy-8+i,1)==receive_guard[i]);CHECK(proc.owned_event_queues()[0]->storage[0]==Lv2OwnedEventQueueReference::Event{});observed_receive=true;std::cout<<"NATURAL raw130 dequeues actual owned event: r4=0xffffffff53505501 r5=0x100 r6=0xa00000021 r7=55; dummy stack unchanged, awaiting guest wrapper stores\n";}
        if(signal_call){CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.running_spu_references()[0]->signal_channels->host_peek_signal(0)==11u&&proc.running_spu_references()[0]->signal_writes==1&&proc.running_spu_references()[0]->signal_reads==0);CHECK(independent_channels->host_write_signal(0,11));observed_write=true;std::cout<<"NATURAL genuine PPU raw184 writes SNR1 value11, pending=1, SPU retired still "<<spu_retired<<", PPU retired="<<retired<<"\n";}
        if(start_call&&start){CHECK(r.cpu.reason==Stop::budget&&proc.spu_group_reference()->started&&!proc.spu_thread_references()[0]->context&&proc.running_spu_references()[0]);const auto& a=*proc.running_spu_references()[0];CHECK(a.context&&a.context->pc==0xd0&&!a.retired&&!a.stop&&a.context->gpr==independent_running->gpr);CHECK(m.user_memory_size().available==quota.available&&p.gpr[3]==0&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);std::cout<<"NATURAL real group start: SPU entry d0, preferred stack 3fff0, first opcode 23816206, active owned context, no SPU instruction yet\n";}
        if(sync_enabled&&proc.running_spu_references()[0]&&proc.running_spu_references()[0]->signal_channels){const auto& a=*proc.running_spu_references()[0];if(synthetic_option){auto d=a.signal_channels->decrementer_state();CHECK(d&&a.signal_channels->shared_decrementer_timebase()==owner&&!d->event_count&&!d->mask&&d->value==(injected?0xffffffffu:3u)&&d->pending==injected);}else CHECK(!a.signal_channels->decrementer_state()&&!a.signal_channels->shared_decrementer_timebase());}
        if(expected_step){const auto& a=*proc.running_spu_references()[0];
            if(mailbox&&expected_step->reason==Stop::running&&expected_step->pc==0x350){CHECK(a.context->gpr[9]==(Spu::Quad{0,0,0,0})&&a.signal_channels->inbound_count()==0u);std::cout<<"NATURAL RCHCNT ch29 returns actual empty count0\n";}
            if(mailbox&&expected_step->reason==Stop::running&&expected_step->pc==0x358){CHECK(independent_channels->host_peek_outbound()==55u&&a.signal_channels->host_peek_outbound()==55u&&!proc.owned_event_queues()[0]->pending);std::cout<<"NATURAL WRCH28 wrote guest data1=55, no event yet\n";}
            if(mailbox&&expected_step->reason==Stop::running&&expected_step->pc==0x35c){const auto& q=*proc.owned_event_queues()[0];CHECK(independent_channels->host_peek_outbound()==55u&&independent_channels->host_peek_interrupt_outbound()==0x0a000021u&&q.pending==1&&a.user_events_admitted==1&&q.storage[0]==(Lv2OwnedEventQueueReference::Event{0xffffffff53505501ull,0x100,0x0000000a00000021ull,55})&&a.signal_channels->inbound_count()==1u&&a.signal_channels->outbound_count()==0u&&a.signal_channels->interrupt_outbound_count()==0u);auto irq=a.signal_channels->host_class2_mailbox_state();CHECK(irq&&!irq->status&&!irq->mask&&!irq->request_issued&&!irq->request_count);CHECK(independent_channels->host_read_outbound()==55u&&independent_channels->host_read_interrupt_outbound()==0x0a000021u&&independent_channels->host_write_class2_mailbox_status(true)&&independent_channels->host_write_inbound(0)==InboundWriteStatus::accepted);observed_event=true;std::cout<<"NATURAL WRCH30 guest word0x0a000021; genuine queue admission source=0xffffffff53505501, thread=0x100, data2=0xa00000021, data3=55; ACK0 only after enqueue; no IRQ\n";}
            if(mailbox&&expected_step->reason==Stop::running&&expected_step->pc==0x360){CHECK(observed_event&&a.context->gpr[3]==(Spu::Quad{0,0,0,0})&&a.signal_channels->inbound_count()==0u);observed_ack=true;std::cout<<"NATURAL RDCH29 consumes actual queue-admission ACK0\n";}
CHECK(a.retired==spu_retired&&a.context->pc==independent_running->pc&&a.context->gpr==independent_running->gpr);if(expected_step->reason==Stop::channel_wait){CHECK(signal&&a.signal_wait&&a.signal_wait->pc==0x90&&a.signal_wait->detail==3&&!a.stop&&a.retired==141&&r.cpu.reason==Stop::budget);if(!observed_wait){observed_wait=true;std::cout<<"NATURAL empty SNR1 RDCH blocks at SPU PC90, retired=141 unchanged, pending=0; PPU continues\n";}}else if(expected_step->reason!=Stop::running){CHECK(a.stop&&a.stop->reason==expected_step->reason&&a.stop->pc==expected_step->pc&&a.stop->opcode==expected_step->opcode&&a.stop->detail==expected_step->detail&&r.cpu.reason==((exit&&expected_step->reason==Stop::signal&&expected_step->detail==0x102)?Stop::budget:Stop::model_limit));}
            if(signal&&observed_write&&!observed_read&&a.signal_reads==1){CHECK(a.retired==142&&a.context->pc==0x94&&a.context->gpr[5][0]==11&&a.signal_channels->signal_count(0)==0u&&!a.signal_wait);observed_read=true;std::cout<<"NATURAL SPU RDCH resumes/consumes value11 once, SPU retired=142, pending=0, next PC94\n";}
            if(branch_target){CHECK(expected_step->reason==Stop::running&&a.context->pc==*branch_target);std::cout<<"NATURAL independently verified BRHNZ retired "<<a.retired<<"\n";}
            if(core_expected){CHECK(expected_step->reason==Stop::running&&a.context->pc==core_pc+4&&a.context->gpr[core_rt]==*core_expected);std::cout<<"NATURAL independently verified core instruction PC0x"<<std::hex<<core_pc<<std::dec<<" retired "<<a.retired<<"\n";}
            if(rotmai_source){CHECK(expected_step->reason==Stop::running&&a.context->pc==0x1cc&&a.retired==40);for(unsigned lane=0;lane<4;++lane){const U x=(*rotmai_source)[lane];const std::int64_t signed_x=x>=0x80000000u?static_cast<std::int64_t>(x)-0x100000000ll:static_cast<std::int64_t>(x);const auto shifted=signed_x<0?-((-signed_x+3)/4):signed_x/4;CHECK(a.context->gpr[7][lane]==static_cast<std::uint32_t>(shifted));}std::cout<<"NATURAL ROTMAI four independent arithmetic word lanes at 1c8, retired #40, next PC1cc\n";}
            if(spu_retired==1){CHECK(a.context->pc==0xd4&&a.context->local.read(0xbe0,8)==0&&a.context->local.read(0xbe8,8)==0);std::cout<<"NATURAL first actual SPU STQR retired at d0, next d4, wrote 16 zero bytes to be0\n";}
            if(exit&&expected_step->reason==Stop::signal&&expected_step->detail==0x102){CHECK(a.thread_exit_status==0u&&a.signal_channels->outbound_count()==0u&&proc.spu_group_reference()->exited_threads==1&&proc.spu_group_reference()->completed&&proc.owned_event_queues()[0]->pending==1&&independent_channels->host_read_outbound()==0u);observed_exit=true;std::cout<<"NATURAL STOP0x102 real status0 consumed once; owned thread exited, all 1/1 completed; genuine queued event retained; PPU continues\n";}
            if(expected_step->reason!=Stop::running&&expected_step->reason!=Stop::channel_wait){for(unsigned i=0;i<Spu::local_size;++i)CHECK(a.context->local.read(i,1)==independent_running->local.read(i,1));std::cout<<"NATURAL SPU stop="<<name(a.stop->reason)<<" pc=0x"<<std::hex<<a.stop->pc<<" opcode=0x"<<a.stop->opcode<<" detail=0x"<<a.stop->detail<<std::dec<<" SPU retired="<<a.retired<<" (PPU separate)\n";}
        }
        if(connect_call){
            if(!connection){CHECK(r.cpu.reason==Stop::unhandled_syscall);}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.spu_thread_references()[0]);const auto& t=*proc.spu_thread_references()[0];
                CHECK(t.id==0x100&&!t.signal_config&&t.context.get()==connect_context&&!t.context->pc);
                for(unsigned q=0;q<64;++q)CHECK(t.user_event_connections[q]==(q==10?0x8d010000u:0u));
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<Spu::local_size;++i)CHECK(t.context->local.read(i,1)==connect_before->read(i,1));for(auto reg:t.context->gpr)for(auto lane:reg)CHECK(!lane);
                CHECK(proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending&&!proc.owned_event_queues()[0]->waiters&&proc.owned_event_queues()[0]->ports==1);
                std::cout<<"NATURAL SPU USER event port 10 connected to real queue 0x8d010000, attachment=1 pending=0 waiters=0; LS and PC/GPR untouched; no event delivery\n";
            }
        }
        if(config_call){
            if(!config){CHECK(r.cpu.reason==Stop::unhandled_syscall);}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.spu_thread_references()[0]);const auto& t=*proc.spu_thread_references()[0];
                CHECK(t.id==0x100&&t.signal_config==0&&t.context.get()==context_before&&!t.context->pc);
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<Spu::local_size;++i)CHECK(t.context->local.read(i,1)==config_before->read(i,1));for(auto reg:t.context->gpr)for(auto lane:reg)CHECK(!lane);
                CHECK(proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending&&!proc.owned_event_queues()[0]->ports);
                std::cout<<"NATURAL SPU notification config=0 (both overwrite), thread remains dormant, LS and PC/GPR untouched; no signal or event\n";
            }
        }
        if(thread_call){
            if(!thread){CHECK(r.cpu.reason==Stop::unhandled_syscall&&!proc.spu_thread_references()[0]);}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.spu_thread_references()[0]);const auto& t=*proc.spu_thread_references()[0];
                CHECK(t.id==0x100&&t.group_id==0x04000100&&!t.slot&&t.image_id==0x22000000&&t.entry==0xd0&&t.name_size==9&&t.option==(synthetic_option?2u:0u)&&t.context&&m.read(out,4)==t.id);
                CHECK(std::string_view(reinterpret_cast<const char*>(t.name.data()),8)=="mythread"&&t.name[8]==0);
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<28;++i)if(i<8||i>=12)CHECK(thread_guard[i]==m.read(out-8+i,1));
                for(unsigned i=0;i<16;++i)CHECK(thread_input[i]==m.read(ti+i,1));for(unsigned i=0;i<12;++i)CHECK(thread_input[16+i]==m.read(ta+i,1));for(unsigned i=0;i<32;++i)CHECK(thread_input[28+i]==m.read(tg+i,1));
                for(auto a:t.arguments)CHECK(a==0);CHECK(t.context->pc==0);for(auto reg:t.context->gpr)for(auto lane:reg)CHECK(!lane);
                Memory independent(Spu::local_size);const auto loaded=load_spu_elf(m.spu_image_backing().first(proc.spu_image_reference()->elf_bytes),independent);CHECK(loaded&&loaded.entry==t.entry);
                for(unsigned i=0;i<Spu::local_size;++i)CHECK(t.context->local.read(i,1)==independent.read(i,1));
                CHECK(proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==1&&proc.spu_image_reference()&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending);
                std::cout<<"NATURAL initialized dormant SPU thread id=0x"<<std::hex<<t.id<<" entry=0x"<<t.entry<<std::dec<<" mythread slot=0 LS independent exact bytes=262144 args=0,0,0,0 PC=0 registers reset not started\n";
            }
        }
        if(queue_call){
            if(!queue){CHECK(r.cpu.reason==Stop::unhandled_syscall&&!proc.owned_event_queues()[0]);}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.owned_event_queues()[0]);const auto& q=*proc.owned_event_queues()[0];
                CHECK(q.id==0x8d010000&&q.protocol==1&&q.type==1&&q.capacity==16&&q.key==0x4242&&q.storage.size()==16&&!q.pending&&!q.waiters&&!q.ports&&m.read(out,4)==q.id);
                CHECK(std::string_view(reinterpret_cast<const char*>(q.name.data()),5)=="myEvQ"&&q.name[5]==0&&q.name[6]==0&&q.name[7]==0);
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<28;++i)if(i<8||i>=12)CHECK(queue_guard[i]==m.read(out-8+i,1));
                for(unsigned i=0;i<16;++i)CHECK(queue_attr[i]==m.read(qa+i,1));
                for(const auto& evt:q.storage)for(auto field:evt)CHECK(!field);
                CHECK(proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads&&proc.spu_image_reference());
                std::cout<<"NATURAL created empty PPU FIFO queue id=0x"<<std::hex<<q.id<<" key=0x"<<q.key<<std::dec<<" myEvQ capacity=16 reserved slots=16 pending=0 waiters=0 ports=0 (no events)\n";
            }
        }
        if(group_call){
            if(!group){CHECK(r.cpu.reason==Stop::unhandled_syscall&&!proc.spu_group_reference()&&m.spu_group_context_backing().empty());}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.spu_group_reference());const auto& g=*proc.spu_group_reference();
                CHECK(g.id==0x04000100&&g.count==1&&g.priority==100&&g.context_bytes==262144&&g.initialized_threads==0&&g.name_size==8&&m.read(out,4)==g.id);
                CHECK(std::string_view(reinterpret_cast<const char*>(g.name.data()),7)=="mygroup"&&g.name[7]==0);
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available+262144==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<28;++i)if(i<8||i>=12)CHECK(group_guard[i]==m.read(out-8+i,1));
                for(unsigned i=0;i<16;++i)CHECK(attr_before[i]==m.read(attr+i,1));
                CHECK(m.spu_group_context_backing().size()==262144);for(auto b:m.spu_group_context_backing())CHECK(b==0);
                CHECK(proc.spu_image_reference()&&m.spu_image_backing().size()==65536);
                std::cout<<"NATURAL created normal empty SPU group id=0x"<<std::hex<<g.id<<std::dec<<" name=mygroup count=1 priority=100 context reserved=262144 bytes initialized_threads=0\n";
            }
        }
        if(observed){
            if(!image){CHECK(r.cpu.reason==Stop::unhandled_import&&!proc.spu_image_reference()&&m.spu_image_backing().empty());for(unsigned i=0;i<32;++i)CHECK(before[i]==m.read(out-8+i,1));}
            else {
                CHECK(r.cpu.reason==Stop::budget&&proc.spu_image_reference());const auto& a=*proc.spu_image_reference();
                CHECK(a.id==0x22000000&&a.descriptor==out&&a.entry==0xd0&&a.segment_count==4&&m.read(out,4)==1&&m.read(out+4,4)==a.id&&!m.read(out+8,8));
                CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available+0x10000==quota.available);
                auto expected=regs;expected[3]=0;CHECK(p.gpr==expected);
                for(unsigned i=0;i<32;++i)if(i<8||i>=24)CHECK(before[i]==m.read(out-8+i,1));
                const auto backing=m.spu_image_backing();CHECK(backing.size()==0x10000);
                for(unsigned i=0;i<a.elf_bytes;++i)CHECK(backing[i]==m.read(src+i,1));
                for(unsigned i=a.elf_bytes;i<backing.size();++i)CHECK(backing[i]==0);
                Memory local(Spu::local_size);auto loaded=load_spu_elf(backing.first(a.elf_bytes),local);CHECK(loaded&&loaded.entry==a.entry);
                for(unsigned i=0;i<Spu::local_size;++i){U expected_byte=0;if(i<0x840)expected_byte=backing[0x100+i];else if(i>=0x880&&i<0xbc0)expected_byte=backing[0x980+i-0x880];CHECK(local.read(i,1)==expected_byte);}
                std::cout<<"NATURAL owned image id=0x"<<std::hex<<a.id<<" entry=0x"<<a.entry<<std::dec<<" ELF bytes="<<a.elf_bytes<<" segments="<<a.segment_count<<" backing="<<backing.size()<<" quota charged=65536 full LS proof=262144 bytes\n";
                for(unsigned i=0;i<a.segment_count;++i){const auto& seg=a.segments[i];std::cout<<"segment "<<i<<" type="<<seg.type<<" LS=0x"<<std::hex<<seg.ls<<" size=0x"<<seg.size<<" offset=0x"<<seg.offset<<std::dec<<"\n";}
            }
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    if(start&&!signal){CHECK(retired==4611&&proc.import_calls()==30&&proc.running_spu_references()[0]&&proc.running_spu_references()[0]->retired==141&&proc.running_spu_references()[0]->stop&&proc.running_spu_references()[0]->stop->reason==Stop::channel_fault&&proc.running_spu_references()[0]->stop->pc==0x90&&proc.running_spu_references()[0]->stop->detail==3);}
    if(connection&&!start){std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));CHECK(tty=="Starting SPU thread group....\n"&&r.syscall==173&&retired==4470&&proc.import_calls()==30);std::cout<<"TTY exact "<<tty.size()<<" bytes: "<<tty;}
    if(signal&&!cleanup){CHECK(observed_wait&&observed_write&&observed_read);const auto& a=*proc.running_spu_references()[0];CHECK(clgt_count==1&&xs_count==1&&br_count>=1&&a.stop);if(!mailbox)std::cout<<"NATURAL genuine guest computed x*3=33 and x*5=55 (not yet delivered)\n";CHECK(a.signal_reads==1&&a.signal_writes==1&&a.signal_channels->signal_count(0)==0u&&proc.owned_event_queues()[0]->ports==1&&proc.owned_event_queues()[0]->pending==(mailbox&&!receive?1u:0u)&&!proc.owned_event_queues()[0]->waiters);if(mailbox&&!exit){CHECK(observed_event&&observed_ack&&a.stop->reason==Stop::signal&&a.stop->detail==0x102&&a.signal_channels->host_peek_outbound()==0u);std::cout<<"NATURAL actual STOP0x102 with real status0 in outbox, still unconsumed; queue event pending, no PPU delivery or fake thread completion\n";}if(exit&&!receive){CHECK(observed_exit&&observed_event&&observed_ack&&a.thread_exit_status==0u&&a.retired==174&&proc.spu_group_reference()->completed&&proc.owned_event_queues()[0]->pending==1&&r.syscall==130);std::cout<<"NATURAL genuine event remains queued before raw130; no manufactured receive or join\n";}if(receive){CHECK(observed_exit&&observed_event&&observed_ack&&observed_receive&&observed_wrapper&&a.retired==174&&a.thread_exit_status==0u&&proc.spu_group_reference()->completed&&!proc.owned_event_queues()[0]->pending);std::cout<<"NATURAL real event delivered by original guest wrapper; no fake join or destruction\n";}std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));if(receive)CHECK(tty=="Starting SPU thread group....\ninput value: 11\nWaiting for SPU to return....\noutput values: 33 55\n"&&(!join?(retired==8293&&proc.import_calls()==38&&r.syscall==178&&r.cpu.pc==0x107c4):observed_join));else if(!receive)CHECK(tty==(exit?"Starting SPU thread group....\ninput value: 11\nWaiting for SPU to return....\n":"Starting SPU thread group....\ninput value: 11\n"));std::cout<<"TTY exact "<<tty.size()<<" bytes: "<<tty;}
    if(teardown){if(synthetic_option)CHECK(injected);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&r.cpu.detail==0xe6f2c1e7&&r.cpu.pc==0x1ff0348&&retired==9206&&proc.import_calls()==53&&spu_retired==174&&!proc.owned_event_queues()[0]&&!proc.spu_group_reference()&&!proc.spu_image_reference()&&!proc.mmapper_address_reservation()&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&!m.mmapper_mapped()&&m.user_memory_size().available==33554432);std::cout<<"NATURAL genuine process exit0; all owned SPU, event queue, mapper backing and VA resources absent, 32MiB quota recovered\n";}
    if(cleanup){CHECK(observed_wait&&observed_write&&observed_read&&observed_event&&observed_ack&&observed_exit&&observed_receive&&observed_wrapper&&observed_join&&observed_disconnect&&observed_destroy&&observed_image_close);std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));CHECK(tty=="Starting SPU thread group....\ninput value: 11\nWaiting for SPU to return....\noutput values: 33 55\n");std::cout<<"TTY exact "<<tty.size()<<" bytes: "<<tty;std::cout<<"FINAL owned group="<<bool(proc.spu_group_reference())<<" image="<<bool(proc.spu_image_reference())<<" queue="<<bool(proc.owned_event_queues()[0])<<" exit-status="<<r.exit_status<<"\n";}
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<" syscall="<<std::dec<<r.syscall<<" retired="<<retired<<" imports="<<proc.import_calls()<<"\n";
}
