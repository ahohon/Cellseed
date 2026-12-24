#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;using W=std::uint32_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
int main(int argc,char** argv){
    CHECK(argc==4&&std::string_view(argv[2])=="--spu-limits-fstat"&&std::string_view(argv[3])=="teardown-joined-mapping");const bool return_put=std::string_view(argv[3])=="teardown-joined-mapping";const bool second_get=return_put||std::string_view(argv[3])=="teardown-dma-second";const bool tags=second_get||std::string_view(argv[3])=="teardown-dma-tag";const bool get=tags||std::string_view(argv[3])=="teardown-dma-get";const bool setup=get||std::string_view(argv[3])=="teardown-dma-setup";const bool teardown=setup||std::string_view(argv[3])=="teardown";const bool cleanup=teardown||std::string_view(argv[3])=="cleanup";const bool join=cleanup||std::string_view(argv[3])=="join";const bool receive=join||std::string_view(argv[3])=="receive";const bool exit=receive||std::string_view(argv[3])=="exit";const bool mailbox=exit||std::string_view(argv[3])=="mailbox";const bool signal=mailbox||std::string_view(argv[3])=="signal";const bool start=signal||std::string_view(argv[3])=="start";const bool connection=start||std::string_view(argv[3])=="connection";const bool config=connection||std::string_view(argv[3])=="config";const bool thread=config||std::string_view(argv[3])=="thread";const bool queue=thread||std::string_view(argv[3])=="queue";const bool group=queue||std::string_view(argv[3])=="group";const bool image=group||std::string_view(argv[3])=="image";const bool prefix=argc>=3&&std::string_view(argv[2])=="--spu-limits-prefix";const bool attribute=prefix||(argc>=3&&std::string_view(argv[2])=="--spu-limits-attribute");const bool priority=attribute||(argc>=3&&std::string_view(argv[2])=="--spu-limits-priority");const bool lbzx=priority||(argc>=3&&std::string_view(argv[2])=="--spu-limits-lbzx");const bool fstat=lbzx||(argc>=3&&std::string_view(argv[2])=="--spu-limits-fstat");const bool ro=fstat||(argc>=3&&std::string_view(argv[2])=="--spu-limits-tls-ro");const bool limits=ro||(argc>=3&&std::string_view(argv[2])=="--spu-limits");std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true,false,true,argc>=3});
    if(!e){std::cerr<<"loader failure: "<<e.error<<"\n";return 1;}CHECK(e.tls&&!e.process_parameters);std::cout<<"No process parameter record; explicit 1MiB page / standard stack reference launch profile\n";
    //std::cout<<"record version=0x"<<std::hex<<params.version<<" sdk=0x"<<params.sdk_version<<std::dec<<" prio="<<params.primary_prio<<" stack="<<Memory::stack_bytes<<" page="<<0x100000<<"\n";
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);if(limits)CHECK(proc.enable_spu_resource_limits_reference());if(image)CHECK(proc.enable_spu_image_reference()&&!proc.enable_spu_image_reference());if(group)CHECK(proc.enable_spu_group_reference()&&!proc.enable_spu_group_reference());if(queue)CHECK(proc.enable_owned_event_queue_reference()&&!proc.enable_owned_event_queue_reference());if(thread)CHECK(proc.enable_spu_thread_reference()&&!proc.enable_spu_thread_reference());if(config)CHECK(proc.enable_spu_signal_config_reference()&&!proc.enable_spu_signal_config_reference());if(connection)CHECK(proc.enable_spu_user_event_connection_reference()&&!proc.enable_spu_user_event_connection_reference());if(start)CHECK(proc.enable_spu_group_start_reference()&&!proc.enable_spu_group_start_reference());if(start)CHECK(proc.enable_spu_group_start_arguments_reference()&&!proc.enable_spu_group_start_arguments_reference());if(signal)CHECK(proc.enable_spu_signal_wait_reference()&&!proc.enable_spu_signal_wait_reference());if(mailbox)CHECK(proc.enable_spu_user_event_mailbox_reference()&&!proc.enable_spu_user_event_mailbox_reference());if(exit)CHECK(proc.enable_spu_thread_exit_reference()&&!proc.enable_spu_thread_exit_reference());if(receive)CHECK(proc.enable_owned_event_receive_reference()&&!proc.enable_owned_event_receive_reference());if(join)CHECK(proc.enable_spu_group_join_reference()&&!proc.enable_spu_group_join_reference());if(cleanup)CHECK(proc.enable_joined_spu_cleanup_reference()&&!proc.enable_joined_spu_cleanup_reference());CHECK(proc.enable_joined_spu_image_close_reference()&&!proc.enable_joined_spu_image_close_reference());if(priority)CHECK(proc.enable_main_priority_query());if(attribute)CHECK(proc.enable_spurs_attribute_reference());if(prefix)CHECK(proc.enable_spurs_prefix_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());if(ro)CHECK(proc.enable_tls_ro_lwmutex_attributes());if(teardown)CHECK(proc.enable_spu_thread_mapped_output_reference()&&!proc.enable_spu_thread_mapped_output_reference());if(setup)CHECK(proc.enable_spu_owned_mapped_dma_setup_reference()&&!proc.enable_spu_owned_mapped_dma_setup_reference());if(get)CHECK(proc.enable_spu_owned_mapped_dma_get_reference()&&!proc.enable_spu_owned_mapped_dma_get_reference());if(tags)CHECK(proc.enable_spu_owned_mapped_dma_tag_reference()&&!proc.enable_spu_owned_mapped_dma_tag_reference());if(second_get)CHECK(proc.enable_spu_owned_mapped_dma_second_get_reference()&&!proc.enable_spu_owned_mapped_dma_second_get_reference());if(return_put)CHECK(proc.enable_spu_owned_mapped_dma_return_put_reference()&&!proc.enable_spu_owned_mapped_dma_return_put_reference());if(return_put)CHECK(proc.enable_spu_sfx_reserved_input_experimental()&&!proc.enable_spu_sfx_reserved_input_experimental()&&!proc.spu_sfx_reserved_input_experimental_used());if(return_put)CHECK(proc.enable_spu_owned_mapped_dma_response_put_reference()&&!proc.enable_spu_owned_mapped_dma_response_put_reference());if(return_put)CHECK(proc.enable_spu_owned_mapped_dma_sync_putf_reference()&&!proc.enable_spu_owned_mapped_dma_sync_putf_reference());if(teardown)CHECK(proc.enable_mmapper_teardown_reference()&&!proc.enable_mmapper_teardown_reference());CHECK(proc.enable_joined_spu_mapping_teardown_reference()&&!proc.enable_joined_spu_mapping_teardown_reference());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());if(fstat)CHECK(proc.enable_stdout_fstat_owned_stack());
    const auto err=proc.imports().bind(b,m,true);if(!err.empty()){std::cerr<<"bind failure: "<<err<<"\n";return 1;}
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"spuparallel.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;Lv2Result r{};unsigned close_count=0,unmap_count=0,free_count=0,address_count=0;U compared_bytes=0,unmap_bytes=0;unsigned image_id=0;
    for(unsigned j=0;j<500000;++j){
        const auto* imp=proc.imports().at_trap(p.pc);W word=0;
        const bool syscall=!imp&&m.fetch32(p.pc,word)&&word==0x44000002;
        if(imp||syscall){std::cout<<"NATURAL "<<(imp?"import ":"syscall ");if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::dec<<p.gpr[11]<<std::hex;std::cout<<" pc=0x"<<p.pc<<std::dec<<" after="<<retired<<"\n";}
        if(imp&&imp->nid==0xe0da8efd){
            CHECK(!close_count&&retired==104163&&proc.import_calls()==288&&proc.spu_image_reference()&&proc.spu_group_reference());
            const auto group=*proc.spu_group_reference();image_id=proc.spu_image_reference()->id;
            CHECK(group.started&&group.completed&&group.joined&&group.count==6&&group.exited_threads==6&&!group.closed_image_id&&proc.spu_sfx_reserved_input_experimental_used());
            const auto owner_bytes=m.spu_group_context_backing().size();const auto available=m.user_memory_size().available;
            CHECK(owner_bytes==6*Spu::local_size&&m.spu_image_backing().size()==Memory::spu_image_backing_bytes&&m.read(p.gpr[3]+4,4)==image_id);
            const auto descriptor=m.read(p.gpr[3],8);const auto descriptor_tail=m.read(p.gpr[3]+8,8);const auto descriptor_ea=p.gpr[3];
            std::vector<std::uint8_t> group_memory(m.spu_group_context_backing().begin(),m.spu_group_context_backing().end());
            std::array<std::unique_ptr<Spu>,6> snapshot{};std::array<const Spu*,6> identities{};std::array<U,6> retired_members{};
            std::array<std::array<std::uint32_t,64>,6> ports{};
            std::array<std::uint64_t,6> thread_ids{};
            std::vector<std::optional<Lv2OwnedEventQueueReference>> queues(proc.owned_event_queues().size());
            CHECK(proc.owned_event_queues().size()<=queues.size());
            for(unsigned k=0;k<proc.owned_event_queues().size();++k)queues[k]=proc.owned_event_queues()[k];
            for(unsigned i=0;i<6;++i){
                const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];
                CHECK(a.context&&a.retired==285&&a.thread_exit_status==0u&&a.stop&&a.stop->reason==Stop::signal&&a.stop->detail==0x102&&a.context->sfx_reserved_input_experimental_used());
                CHECK(a.signal_reads==1&&a.signal_writes==1&&a.signal_channels->counters().gets==2&&a.signal_channels->counters().puts==3&&a.signal_channels->owned_mapped_tag_state()==(MfcOwnedMappedTagState{2,std::nullopt,3}));
                CHECK(!t.context&&t.image_id==image_id&&t.group_id==group.id&&t.slot==i);
                snapshot[i]=std::make_unique<Spu>(*a.context);identities[i]=a.context.get();retired_members[i]=a.retired;ports[i]=t.user_event_connections;thread_ids[i]=t.id;
            }
            for(unsigned i=0;i<24;++i)CHECK(m.read(0x20000100+4*i,4)==2*(i+1));
            const auto before=m;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr[3]==0&&!proc.spu_image_reference()&&m.spu_image_backing().empty()&&m.user_memory_size().available==available+Memory::spu_image_backing_bytes);
            const auto& g=*proc.spu_group_reference();CHECK(g.id==group.id&&g.count==group.count&&g.priority==group.priority&&g.name==group.name&&g.context_bytes==group.context_bytes&&g.initialized_threads==group.initialized_threads&&g.started==group.started&&g.completed==group.completed&&g.joined==group.joined&&g.exited_threads==group.exited_threads&&g.group_exit_status==group.group_exit_status&&g.closed_image_id==image_id);
            CHECK(m.read(descriptor_ea,8)==descriptor&&m.read(descriptor_ea+8,8)==descriptor_tail);
            CHECK(std::equal(group_memory.begin(),group_memory.end(),m.spu_group_context_backing().begin(),m.spu_group_context_backing().end()));
            for(unsigned i=0;i<6;++i){const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];CHECK(a.context.get()==identities[i]&&a.retired==retired_members[i]&&a.context->local.flat_bytes_equal(snapshot[i]->local)&&a.context->gpr==snapshot[i]->gpr&&a.context->pc==snapshot[i]->pc&&a.context->floating_status()==snapshot[i]->floating_status()&&a.thread_exit_status==0u&&a.stop&&a.stop->reason==Stop::signal&&a.stop->detail==0x102&&t.id==thread_ids[i]&&t.image_id==image_id&&t.user_event_connections==ports[i]);compared_bytes+=Spu::local_size;}
            for(unsigned k=0;k<proc.owned_event_queues().size();++k){const auto& q=proc.owned_event_queues()[k];CHECK(bool(q)==bool(queues[k]));if(q)CHECK(q->id==queues[k]->id&&q->ports==queues[k]->ports&&q->storage==queues[k]->storage&&q->pending==queues[k]->pending&&q->waiters==queues[k]->waiters);}
            for(unsigned i=0;i<Memory::mmapper_object_bytes;i+=8)CHECK(m.read(Memory::mmapper_map_base+i,8)==before.read(Memory::mmapper_map_base+i,8));
            compared_bytes+=group_memory.size()+Memory::mmapper_object_bytes;++close_count;
            std::cout<<"NATURAL after real completed join, image backing alone closed; quota +65536; historical group association and 6 LS/metadata/ports/mapping preserved exactly, bytes="<<compared_bytes<<"\n";
        }else if(imp&&imp->nid==0x4643ba6e&&!unmap_count){
            CHECK(close_count==1&&proc.spu_group_reference()&&proc.spu_group_reference()->closed_image_id==image_id&&proc.spu_group_reference()->joined&&m.mmapper_mapped());
            CHECK(p.gpr[3]==Memory::mmapper_map_base&&p.gpr[4]==0xd0100c40&&m.mmapper_backing_size()==Memory::mmapper_object_bytes);
            const auto prior=m;const auto avail=m.user_memory_size().available;const auto out=p.gpr[4];
            std::array<std::unique_ptr<Spu>,6> ls{};std::array<const Spu*,6> identities{};
            for(unsigned i=0;i<6;++i){const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];CHECK(a.signal_channels->owned_mapped_sync_retired_quiescent(m,*a.context,t.arguments[0]));ls[i]=std::make_unique<Spu>(*a.context);identities[i]=a.context.get();}
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr[3]==0&&m.read(out,4)==0x08000001&&!m.mmapper_mapped()&&!m.covers(Memory::mmapper_map_base,1)&&m.mmapper_backing_size()==Memory::mmapper_object_bytes&&m.user_memory_size().available==avail);
            CHECK(proc.spu_group_reference()->joined&&proc.spu_group_reference()->closed_image_id==image_id&&proc.mmapper_memory_object()&&proc.mmapper_address_reservation());
            auto copy=m;CHECK(copy.map_mmapper_object(Memory::mmapper_map_base)); // isolated proof clone only, no guest remap.
            for(unsigned i=0;i<Memory::mmapper_object_bytes;i+=8)CHECK(copy.read(Memory::mmapper_map_base+i,8)==prior.read(Memory::mmapper_map_base+i,8));
            for(unsigned i=0;i<6;++i){const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];CHECK(a.context.get()==identities[i]&&a.context->local.flat_bytes_equal(ls[i]->local)&&a.context->gpr==ls[i]->gpr&&a.context->pc==ls[i]->pc&&a.context->floating_status()==ls[i]->floating_status()&&a.retired==285&&a.thread_exit_status==0u&&a.signal_channels->owned_mapped_sync_retired_quiescent(m,*a.context,t.arguments[0]));}
            CHECK(std::equal(prior.spu_group_context_backing().begin(),prior.spu_group_context_backing().end(),m.spu_group_context_backing().begin(),m.spu_group_context_backing().end()));
            unmap_bytes=Memory::mmapper_object_bytes+2*6*Spu::local_size;++unmap_count;std::cout<<"NATURAL real unmap detaches exactly owned mapping, writes handle, no quota change; historical joined group and physical bytes intact, bytes="<<unmap_bytes<<"\n";
        }else if(imp&&imp->nid==0x409ad939&&!free_count){
            CHECK(unmap_count==1&&!m.mmapper_mapped()&&m.mmapper_backing_size()==Memory::mmapper_object_bytes&&p.gpr[3]==0x08000001);
            const auto avail=m.user_memory_size().available;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&m.user_memory_size().available==avail+Memory::mmapper_object_bytes&&proc.spu_group_reference()->closed_image_id==image_id);++free_count;
            std::cout<<"NATURAL actual detached physical handle free, quota +1048576; historical group remains\n";
        }else if(syscall&&p.gpr[11]==331&&!address_count){
            CHECK(free_count==1&&proc.mmapper_address_reservation()&&p.gpr[3]==Memory::mmapper_map_base);
            const auto avail=m.user_memory_size().available;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.mmapper_address_reservation()&&m.user_memory_size().available==avail&&proc.spu_group_reference()->closed_image_id==image_id);++address_count;
            std::cout<<"NATURAL actual empty VA reservation released, no quota change\n";
        }else if(imp&&imp->nid==0x4643ba6e){
            CHECK(unmap_count==1&&free_count==1&&p.gpr[3]==0&&!m.mmapper_mapped());
            const auto out=p.gpr[4],old=m.read(out,4);const auto avail=m.user_memory_size().available;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&static_cast<W>(p.gpr[3])==0x80010002u&&m.read(out,4)==old&&m.user_memory_size().available==avail);
            std::cout<<"NATURAL empty-address unmap sentinel refused EINVAL, caller output unchanged\n";
        }else if(imp&&imp->nid==0x409ad939){
            CHECK(free_count==1&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&p.gpr[3]==0x08000001);
            const auto avail=m.user_memory_size().available;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&static_cast<W>(p.gpr[3])==0x80010005u&&m.user_memory_size().available==avail);
            std::cout<<"NATURAL retired handle free sentinel refused ESRCH, quota unchanged\n";
        }else{r=proc.run(p,m,1);retired+=r.cpu.retired;}
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(close_count==1&&compared_bytes==4194304&&unmap_count==1&&free_count==1&&address_count==1&&unmap_bytes==4194304&&proc.spu_sfx_reserved_input_experimental_used());
    CHECK(retired==107333&&proc.import_calls()==311&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&r.cpu.detail==0xe6f2c1e7&&p.pc==0x1ff034c);
    CHECK(!proc.spu_group_reference()&&!proc.spu_image_reference()&&m.spu_group_context_backing().empty()&&m.spu_image_backing().empty()&&!proc.mmapper_address_reservation()&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&!m.mmapper_mapped()&&m.user_memory_size().available==33554432);
    for(const auto& a:proc.running_spu_references())CHECK(!a);
    for(const auto& t:proc.spu_thread_references())CHECK(!t);
    for(const auto& q:proc.owned_event_queues())CHECK(!q);
    std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));
    CHECK(tty.size()==1069&&tty.ends_with("Closing image... 00000000\n")&&tty.find("Output array:  2 4 6 8 10 12 14 16 18 20 22 24 26 28 30 32 34 36 38 40 42 44 46 48\n")!=std::string::npos);
    std::cout<<"NATURAL unmap/free/address counters "<<unmap_count<<"/"<<free_count<<"/"<<address_count<<"\n";
    std::cout<<"NATURAL PPU retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<p.pc<<" detail=0x"<<r.cpu.detail<<std::dec<<" exit="<<r.exit_status<<"\n";
    std::cout<<"TTY observed "<<tty.size()<<" bytes:\n"<<tty<<"\n";
    std::cout<<"Final owns group="<<bool(proc.spu_group_reference())<<" image="<<bool(proc.spu_image_reference())<<" group backing="<<m.spu_group_context_backing().size()<<" image backing="<<m.spu_image_backing().size()<<" available="<<m.user_memory_size().available<<"\n";
}
