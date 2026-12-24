#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <iomanip>
using namespace cellseed;
using U=std::uint64_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
int main(int argc,char** argv){
    CHECK(argc==2||argc==3);const bool combined_review=argc==3&&std::string_view(argv[2])=="--spu-limits-instance-review-combined";const bool exception_queue_review=combined_review||(argc==3&&std::string_view(argv[2])=="--spu-limits-instance-review-exception-queue");const bool instance_review=exception_queue_review||(argc==3&&std::string_view(argv[2])=="--spu-limits-instance-review");const bool prefix=instance_review||(argc==3&&std::string_view(argv[2])=="--spu-limits-prefix");const bool attribute=prefix||(argc==3&&std::string_view(argv[2])=="--spu-limits-attribute");const bool priority=attribute||(argc==3&&std::string_view(argv[2])=="--spu-limits-priority");const bool lbzx=priority||(argc==3&&std::string_view(argv[2])=="--spu-limits-lbzx");const bool fstat=lbzx||(argc==3&&std::string_view(argv[2])=="--spu-limits-fstat");const bool ro=fstat||(argc==3&&std::string_view(argv[2])=="--spu-limits-tls-ro");const bool limits=ro||(argc==3&&std::string_view(argv[2])=="--spu-limits");std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true,false,true,argc==3});
    if(!e){std::cerr<<"loader failure: "<<e.error<<"\n";return 1;}CHECK(e.tls&&e.process_parameters);const auto params=*e.process_parameters;
    std::cout<<"record version=0x"<<std::hex<<params.version<<" sdk=0x"<<params.sdk_version<<std::dec<<" prio="<<params.primary_prio<<" stack="<<params.primary_stacksize<<" page="<<params.malloc_pagesize<<"\n";
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);if(limits)CHECK(proc.enable_spu_resource_limits_reference());if(priority)CHECK(proc.enable_main_priority_query());if(attribute)CHECK(proc.enable_spurs_attribute_reference());if(prefix)CHECK(proc.enable_spurs_prefix_reference());if(exception_queue_review)CHECK(proc.enable_spu_image_reference()&&proc.enable_spu_group_reference()&&proc.enable_spu_thread_reference()&&proc.enable_owned_event_queue_reference()&&proc.enable_spu_group_exception_queue_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());if(ro)CHECK(proc.enable_tls_ro_lwmutex_attributes());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());if(fstat)CHECK(proc.enable_stdout_fstat_owned_stack());
    if(combined_review){
        CHECK(proc.enable_sparse_owned_semaphores()&&proc.enable_lwcond_reference()&&proc.enable_owned_local_event_port_reference()&&proc.enable_spu_user_event_connection_reference()&&proc.enable_spu_common_event_port_reference()&&proc.enable_owned_event_receive_reference());
        CHECK(proc.enable_spu_thread_mapped_output_reference()&&proc.enable_spu_signal_config_reference()&&proc.enable_spu_group_start_reference()&&proc.enable_spu_group_start_arguments_reference()&&proc.enable_spu_signal_wait_reference());
        CHECK(proc.enable_spu_owned_mapped_dma_setup_reference()&&proc.enable_spu_owned_mapped_dma_get_reference()&&proc.enable_spu_owned_mapped_dma_tag_reference()&&proc.enable_spu_owned_mapped_dma_second_get_reference()&&proc.enable_spu_owned_mapped_dma_return_put_reference());
        CHECK(proc.enable_spu_user_event_mailbox_reference()&&proc.enable_spu_thread_exit_reference()&&proc.enable_spu_group_join_reference());
        // The current PPU worker scheduler and sparse resource profiles cannot coexist.
        CHECK(!proc.enable_thread_pair());
    }
    const auto no_instances=[&](){
        CHECK(!proc.spu_image_reference()&&!proc.spu_group_reference()&&proc.semaphores().empty()&&proc.lwcond_queues().empty());
        for(const auto& t:proc.spu_thread_references())CHECK(!t);
        for(const auto& t:proc.running_spu_references())CHECK(!t);
        for(const auto& q:proc.owned_event_queues())CHECK(!q);
        for(const auto& port:proc.owned_local_event_ports())CHECK(!port);
    };
    const auto err=proc.imports().bind(b,m,true);if(!err.empty()){std::cerr<<"bind failure: "<<err<<"\n";return 1;}
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=params.malloc_pagesize;
    CHECK(m.map_main_stack(params.primary_stacksize));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"spurs.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0,lbzx_count=0,priority_count=0,attribute_count=0,prefix_count=0,allocation_calls=0,allocation_returns=0,instance_calls=0,allocation_pointer=0;Lv2Result r{};bool pre_lbzx_checkpoint=false;std::uint32_t checkpoint_opcode=0;
    for(unsigned j=0;j<100000;++j){
        std::uint32_t w=0;const auto* imp=proc.imports().at_trap(p.pc);const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;const bool spu_init=syscall&&p.gpr[11]==169;
        if(fstat&&!lbzx&&p.pc==0x17d10){
            CHECK(!imp&&m.fetch32(p.pc,w)&&w==0x7d4750ae&&r.cpu.reason==Stop::budget&&r.cpu.pc==p.pc);
            pre_lbzx_checkpoint=true;checkpoint_opcode=w;
            std::cout<<"OBSERVER pre-LBZX budget boundary: original instruction fetched, not executed pc=0x"<<std::hex<<p.pc<<" opcode=0x"<<w<<std::dec<<" after="<<retired<<"\n";
            break;
        }
        if(imp||syscall){std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::dec<<p.gpr[11]<<std::hex;
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";}
        // Observer only: no SPURS instance initialization or production state change.
        if(instance_review&&p.pc==0x106ac){
            CHECK(allocation_calls==0&&p.gpr[3]==128&&p.gpr[4]==4096&&m.fetch32(p.pc,w)&&w==0x4800362d);
            ++allocation_calls;std::cout<<"NATURAL guest memalign call 128,4096 at retirement "<<retired<<"\n";
        }
        if(instance_review&&p.pc==0x106b0){
            CHECK(allocation_calls==1&&allocation_returns==0&&p.gpr[3]==0x20000480&&!(p.gpr[3]&127));
            allocation_pointer=p.gpr[3];++allocation_returns;std::cout<<"NATURAL guest memalign returned 0x"<<std::hex<<allocation_pointer<<std::dec<<" at retirement "<<retired<<"\n";
        }
        const bool observed_instance=instance_review&&imp&&imp->library=="cellSpurs"&&imp->nid==0xaa6269a8;
        std::array<std::uint8_t,4112> instance_before{};
        std::array<std::uint8_t,528> instance_attr_before{};
        const auto instance_regs=p.gpr;const auto instance_lr=p.lr,instance_ctr=p.ctr;
        const auto sem_before=proc.semaphores().size(),mutex_before=proc.lwmutex_queues().size();
        if(observed_instance){
            if(combined_review)no_instances();
            const auto dest=p.gpr[3],attr=p.gpr[4];
            CHECK(instance_calls==0&&allocation_returns==1&&dest==allocation_pointer&&p.gpr[28]==dest&&!(dest&127)&&attr==0xd0100b00);
            CHECK(m.mmapper_mapped()&&proc.mmapper_memory_object()&&dest>=Memory::mmapper_map_base+8&&dest-Memory::mmapper_map_base+4104<=m.mmapper_backing_size());
            CHECK(m.covers(dest-8,4112)&&m.data_prefix(dest-8,4112,false)==0&&m.data_prefix(dest-8,4112,true)==0&&m.data_prefix(attr-8,528,false)==528);
            const auto& a=*proc.spurs_attribute_reference();CHECK(a.address==attr&&a.revision==2&&a.sdk_version==0x330000&&a.n_spus==6&&a.spu_priority==250&&a.ppu_priority==1000&&a.exit_if_no_work&&a.prefix_size==11);
            const std::array<U,5> fields{2,0x330000,6,250,1000};for(unsigned i=0;i<5;++i)CHECK(m.read(attr+4*i,4)==fields[i]);
            CHECK(m.read(attr+20,1)==1&&m.read(attr+36,4)==11);std::string s;for(unsigned i=0;i<11;++i)s.push_back(static_cast<char>(m.read(attr+21+i,1)));CHECK(s=="samplespurs");
            for(unsigned i=32;i<36;++i)CHECK(m.read(attr+i,1)==0);
            for(unsigned i=40;i<512;++i)CHECK(m.read(attr+i,1)==0);
            for(unsigned i=0;i<instance_before.size();++i)instance_before[i]=static_cast<std::uint8_t>(m.read(dest-8+i,1));
            for(unsigned i=0;i<instance_attr_before.size();++i)instance_attr_before[i]=static_cast<std::uint8_t>(m.read(attr-8+i,1));
            CHECK(proc.spu_resource_limits()&&proc.spu_resource_limits()->managed_limit==6&&proc.spu_resource_limits()->raw_limit==0&&sem_before==0);
            std::cout<<"NATURAL instance preflight: first-gen 4096 bytes, 128-aligned, mapped backing "<<m.mmapper_backing_size()<<", CPU covers entire span; generic HLE data_prefix refuses; no SPU reservation rights established; no init admitted\n";
        }
        const bool observed_prefix=prefix&&imp&&imp->library=="cellSpurs"&&imp->nid==0x07529113;
        const auto prefix_regs=p.gpr;
        std::array<U,528> prefix_before{};
        if(observed_prefix){
            CHECK(prefix_count==0 && p.gpr[3]==0xd0100b00 && p.gpr[4]==0x10000118 && p.gpr[5]==11);
            for(unsigned i=0;i<528;++i)prefix_before[i]=m.read(p.gpr[3]-8+i,1);
            std::string source;for(unsigned i=0;i<11;++i)source.push_back(static_cast<char>(m.read(p.gpr[4]+i,1)));CHECK(source=="samplespurs");
        }
        const bool observed_attribute=attribute&&imp&&imp->library=="cellSpurs"&&imp->nid==0x95180230;
        const auto attr_regs=p.gpr;
        std::array<U,16> attr_guards{};
        if(observed_attribute){
            CHECK(attribute_count==0 && p.gpr[3]==0xd0100b00 && p.gpr[4]==2 && p.gpr[5]==0x330000 && p.gpr[6]==6 && p.gpr[7]==250 && p.gpr[8]==1000 && p.gpr[9]==1);
            for(unsigned i=0;i<8;++i){attr_guards[i]=m.read(p.gpr[3]-8+i,1);attr_guards[8+i]=m.read(p.gpr[3]+512+i,1);}
            std::cout<<"NATURAL attribute sp=0x"<<std::hex<<p.gpr[1]<<" addr=0x"<<p.gpr[3]<<std::dec<<" SPU priority="<<p.gpr[7]<<" PPU priority="<<p.gpr[8]<<" exit="<<p.gpr[9]<<"\n";
        }
        const bool observed_priority=priority&&syscall&&p.gpr[11]==48;
        const auto priority_out=p.gpr[4];
        const auto priority_regs=p.gpr;
        if(observed_priority)CHECK(priority_count==0 && p.gpr[3]==1 && priority_out==0xd0100e24 && m.covers(priority_out,4));
        const bool observed_tls_create=imp&&imp->nid==0x2f85c0ef&&m.owned_initial_tls_range(p.gpr[3],24);
        const auto target=p.gpr[3];
        if(observed_tls_create){
            std::cout<<"NATURAL TLS lwmutex target 0x"<<std::hex<<p.gpr[3]<<" attr 0x"<<p.gpr[4]<<" attr words";
            for(unsigned k=0;k<4;++k)std::cout<<" "<<m.read(p.gpr[4]+k*4,4);
            std::cout<<" ctl words";for(unsigned k=0;k<6;++k)std::cout<<" "<<m.read(p.gpr[3]+k*4,4);
            std::cout<<std::dec<<" readable="<<m.data_prefix(p.gpr[4],16,false)<<" writable="<<m.data_prefix(p.gpr[4],16,true)<<"\n";
        }
        const bool observed_fstat=syscall&&p.gpr[11]==809&&p.gpr[3]==1;
        const auto out=p.gpr[4];std::array<U,15> fstat_words{};
        if(observed_fstat)for(unsigned i=0;i<15;++i)fstat_words[i]=m.read(out-4+4*i,4);
        const bool observed_lbzx=lbzx&&!imp&&m.fetch32(p.pc,w)&&(w>>26)==31&&((w>>1)&1023)==87;
        const unsigned rt=(w>>21)&31,ra=(w>>16)&31,rb=(w>>11)&31;
        const auto ea=observed_lbzx?(ra?p.gpr[ra]:0)+p.gpr[rb]:0;
        const auto value=observed_lbzx?m.read(ea,1):0;
        const auto old_cr=p.cr,old_xer=p.xer;const auto old_pc=p.pc;
        const auto before=p.gpr;const auto quota=m.user_memory_size();const auto clock=proc.clock_us(),imports=proc.import_calls(),tty=proc.tty().size();
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(observed_instance){
            if(combined_review)no_instances();
            CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.detail==0xaa6269a8&&r.cpu.retired==1&&p.gpr==instance_regs&&p.lr==instance_lr&&p.ctr==instance_ctr&&p.cr==old_cr&&p.xer==old_xer&&retired==14218);
            CHECK(proc.semaphores().size()==sem_before&&proc.lwmutex_queues().size()==mutex_before&&proc.clock_us()==clock&&proc.tty().size()==tty&&proc.import_calls()==imports+1&&m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available);
            for(unsigned i=0;i<instance_before.size();++i)CHECK(m.read(instance_regs[3]-8+i,1)==instance_before[i]);
            for(unsigned i=0;i<instance_attr_before.size();++i)CHECK(m.read(instance_regs[4]-8+i,1)==instance_attr_before[i]);
            std::cout<<"NATURAL untouched instance+guards 4112, attribute+guards 528, all 4640 bytes exact; quotas unchanged, no semaphores added\n";
            const auto dump=[](std::string_view label,const auto& bytes){std::cout<<label<<' ';for(auto v:bytes)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);std::cout<<std::dec<<'\n';};
            dump("INSTANCE_GUARDED_HEX",instance_before);dump("ATTRIBUTE_GUARDED_HEX",instance_attr_before);++instance_calls;
        }
        if(observed_prefix){
            auto expected=prefix_regs;expected[3]=0;CHECK(r.cpu.reason==Stop::budget && retired==13289 && p.gpr==expected && proc.spurs_attribute_reference()->prefix_size==11);
            const auto addr=prefix_regs[3],source=prefix_regs[4];
            for(unsigned i=0;i<528;++i){U wanted=prefix_before[i];if(i>=29&&i<40)wanted=m.read(source+i-29,1);if(i==47)wanted=11;CHECK(m.read(addr-8+i,1)==wanted);}
            ++prefix_count;std::cout<<"NATURAL prefix samplespurs, length 11, exact 528 bytes incl guards\n";
        }
        if(observed_attribute){
            auto expected=attr_regs;expected[3]=0;CHECK(r.cpu.reason==Stop::budget && retired==12406 && p.gpr==expected && proc.spurs_attribute_reference());
            auto addr=attr_regs[3];for(unsigned i=0;i<5;++i)CHECK(m.read(addr+4*i,4)==attr_regs[4+i]);CHECK(m.read(addr+20,1)==1);
            for(unsigned i=21;i<512;++i)CHECK(m.read(addr+i,1)==0);
            for(unsigned i=0;i<8;++i)CHECK(m.read(addr-8+i,1)==attr_guards[i] && m.read(addr+512+i,1)==attr_guards[8+i]);
            ++attribute_count;std::cout<<"NATURAL attribute initialized 512 bytes, 16 guard bytes unchanged; no SPURS instance\n";
        }
        if(observed_priority){
            auto expected=priority_regs;expected[3]=0;
            CHECK(r.cpu.reason==Stop::budget && retired==7198 && p.gpr==expected && m.read(priority_out,4)==params.primary_prio);
            ++priority_count;std::cout<<"NATURAL main PPU priority="<<params.primary_prio<<" at retirement "<<retired<<"\n";
        }
        if(observed_lbzx){
            auto expected=before;expected[rt]=value;
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==expected&&p.cr==old_cr&&p.xer==old_xer&&p.pc==old_pc+4);
            ++lbzx_count;
            if(lbzx_count==1)CHECK(retired==6055&&old_pc==0x17d10&&w==0x7d4750ae&&ea==0x10000389&&value==0x31);
            std::cout<<"NATURAL LBZX pc=0x"<<std::hex<<old_pc<<" EA=0x"<<ea<<" byte=0x"<<value<<std::dec<<" after="<<retired<<"\n";
        }
        if(fstat&&observed_fstat&&r.cpu.reason==Stop::budget){
            CHECK(static_cast<std::uint32_t>(p.gpr[3])==0x8001002a&&proc.stdout_fstat_errors()==1);
            for(unsigned i=0;i<15;++i)CHECK(m.read(out-4+4*i,4)==fstat_words[i]);
            std::cout<<"NATURAL stdout fstat EBADF, all 60 output+guard bytes unchanged after="<<retired<<"\n";
        }
        if(ro&&observed_tls_create&&r.cpu.reason==Stop::budget){
            CHECK(p.gpr[3]==0);
            bool found=false;for(const auto& q:proc.lwmutex_queues())if(q.control==target){found=true;std::cout<<"NATURAL TLS owned queue accepted control=0x"<<std::hex<<target<<" id=0x"<<q.id<<std::dec<<" after="<<retired<<"\n";}
            CHECK(found);
        }
        if(spu_init&&r.cpu.reason==Stop::budget&&proc.spu_resource_limits()){
            const auto& state=*proc.spu_resource_limits();
            CHECK(state.requested_total==6&&state.raw_limit==0&&state.managed_limit==6&&p.gpr[3]==0);
            auto expected=before;expected[3]=0;CHECK(retired==2093&&r.cpu.retired==1&&p.gpr==expected&&proc.clock_us()==clock&&proc.import_calls()==imports&&proc.tty().size()==tty);
            CHECK(m.user_memory_size().total==quota.total&&m.user_memory_size().available==quota.available&&m.mmapper_mapped());

            std::cout<<"NATURAL SPU limits recorded: six managed, zero raw; no SPU group/thread/task created\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    if(instance_review)CHECK(instance_calls==1&&allocation_calls==1&&allocation_returns==1);
    if(prefix){
        CHECK(prefix_count==1&&attribute_count==1&&priority_count==1&&retired==14218&&proc.import_calls()==61&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0a88&&r.cpu.detail==0xaa6269a8&&p.gpr[3]==0x20000480&&p.gpr[4]==0xd0100b00);
        std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));
        CHECK(tty=="sysSpuInitialize return 0\nsysThreadGetId return 0 ppu_thread_id 1\nsysThreadGetPriority return 0 ppu_prio 1001\nInitializing spurs\nInitializing spurs attribute\nSetting name prefix\nInitializing with attribute\n");
    }
    if(attribute&&!prefix){
        CHECK(attribute_count==1&&priority_count==1&&retired==13289&&proc.import_calls()==58&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0808&&r.cpu.detail==0x07529113&&p.gpr[3]==0xd0100b00&&p.gpr[4]==0x10000118&&p.gpr[5]==11);
        std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));
        CHECK(tty=="sysSpuInitialize return 0\nsysThreadGetId return 0 ppu_thread_id 1\nsysThreadGetPriority return 0 ppu_prio 1001\nInitializing spurs\nInitializing spurs attribute\nSetting name prefix\n");
    }
    if(priority&&!attribute){
        CHECK(priority_count==1&&retired==12406&&proc.import_calls()==55&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff07e8&&r.cpu.detail==0x95180230&&p.gpr[3]==0xd0100b00&&p.gpr[4]==2&&p.gpr[5]==0x330000&&p.gpr[6]==6);
        std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));
        CHECK(tty=="sysSpuInitialize return 0\nsysThreadGetId return 0 ppu_thread_id 1\nsysThreadGetPriority return 0 ppu_prio 1001\nInitializing spurs\nInitializing spurs attribute\n");
    }
    if(lbzx&&!priority){
        CHECK(lbzx_count==1&&retired==7198&&proc.import_calls()==36&&r.cpu.reason==Stop::unhandled_syscall&&r.cpu.pc==0x1067c&&r.cpu.opcode==0x44000002&&r.syscall==48&&p.gpr[3]==1&&p.gpr[4]==0xd0100e24);
        std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));
        CHECK(tty=="sysSpuInitialize return 0\nsysThreadGetId return 0 ppu_thread_id 1\n");
    }
    if(fstat&&!lbzx){
        CHECK(pre_lbzx_checkpoint&&lbzx_count==0&&retired==6054&&proc.import_calls()==33&&r.cpu.reason==Stop::budget&&r.cpu.pc==0x17d10&&checkpoint_opcode==0x7d4750ae&&proc.stdout_fstat_errors()==1);
        CHECK(proc.tty().size()==26);std::string tty;for(auto ch:proc.tty())tty.push_back(static_cast<char>(ch.value));CHECK(tty=="sysSpuInitialize return 0\n");
        const auto ea=p.gpr[7]+p.gpr[10];CHECK(m.covers(ea,1));
        std::cout<<"NATURAL LBZX operands r7=0x"<<std::hex<<p.gpr[7]<<" r10=0x"<<p.gpr[10]<<" EA=0x"<<ea<<" source byte=0x"<<m.read(ea,1)<<std::dec<<"\n";
    }
    if(ro&&!fstat){
        CHECK(retired==3236&&proc.import_calls()==26&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x11494&&r.cpu.opcode==0x44000002&&r.syscall==809&&p.gpr[3]==1&&p.gpr[4]==0xd0100180&&p.gpr[5]==0xd01002c0);
        CHECK(proc.spu_resource_limits()&&proc.tty().empty());
        for(U target:{0x1fd15d8ull,0x1fd1698ull,0x1fd1758ull}){bool found=false;for(const auto& q:proc.lwmutex_queues())if(q.control==target)found=true;CHECK(found);}
    }
    if(limits&&!ro){
        CHECK(retired==2644&&proc.import_calls()==22&&r.cpu.reason==Stop::memory&&r.cpu.pc==0x1ff01b8&&r.cpu.opcode==0x44000002&&r.cpu.detail==0x2f85c0ef);
        CHECK(p.gpr[3]==0x1fd15d8&&p.gpr[4]==0x100005f8&&proc.spu_resource_limits()&&proc.tty().empty());
    }
    std::cout<<(pre_lbzx_checkpoint?"OBSERVER stop=":"NATURAL stop=")<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<" syscall="<<std::dec<<r.syscall<<" retired="<<retired<<" imports="<<proc.import_calls()<<"\n";
    std::cout<<"NATURAL LBZX count="<<lbzx_count<<"\n";
    std::cout<<"TTY "<<proc.tty().size()<<" bytes: ";for(auto ch:proc.tty())std::cout<<static_cast<char>(ch.value);std::cout<<"\n";
}
