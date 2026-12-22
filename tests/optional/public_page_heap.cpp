#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
#define REQUIRE(c) do { if(!(c)) throw std::runtime_error(#c); } while(false)
// These probes observe unchanged public guests; the surrounding Python harness
// pins bytes and names. No branch, trap, TTY byte or return value is injected.
int main(int argc,char** argv) try {
    REQUIRE(argc==3);
    const std::string_view guest=argv[2]; const bool basic=guest=="basic.ppu.elf";
    REQUIRE(basic || guest=="primitives.ppu.elf");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate); REQUIRE(in && in.tellg()==(basic?89100:196632));in.seekg(0);
    std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in),{}};
    Memory mem(1u<<25);auto image=load_elf(data,mem,{false,true}); REQUIRE(image && image.tls);
    Ppu p;p.pc=image.entry;p.gpr[2]=image.toc;p.gpr[11]=image.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=image.tls->va;p.gpr[9]=image.tls->filesz;p.gpr[10]=image.tls->memsz;
    Lv2Process proc(image.tls);REQUIRE(proc.imports().bind(data,mem,true).empty() && mem.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{guest};REQUIRE(install_entry_arguments(p,mem,args,{}));
    const auto bytes=basic?0x100000u:0x300000u;unsigned allocations=0,write_calls=0,gcm_calls=0;
    std::uint64_t total=0;Lv2Result r{};
    for(unsigned steps=0;steps<12000;++steps){
        const auto pc=p.pc, out=p.gpr[5];const bool sc=mem.read(pc,4)==0x44000002;
        const bool alloc=sc && p.gpr[11]==348 && pc==(basic?0x15bd4u:0x1b334u);
        const bool tty=sc && p.gpr[11]==403 && pc==0x1255c;
        if(alloc) {
            REQUIRE(!allocations && p.gpr[3]==bytes && p.gpr[4]==0x400 && mem.valid_output(out,4));
            REQUIRE(mem.read(out,4)==0 && mem.user_memory_size().available==0x400000);
        }
        if(tty){REQUIRE(basic && p.gpr[3]==0 && p.gpr[5]==13 && proc.tty().empty());++write_calls;}
        const auto* bind=proc.imports().at_trap(pc);
        const bool gcm=bind && bind->library=="cellGcmSys" && bind->nid==0x15bae46b;
        std::uint64_t output_before=0;
        if(gcm){
            REQUIRE(!basic && sc && !proc.gcm_init_probe());
            REQUIRE(p.gpr[3]==0x30be0 && p.gpr[4]==0x10000 && p.gpr[5]==0x100000 && p.gpr[6]==0x30100000);
            output_before=mem.read(0x30be0,4);++gcm_calls;
        }
        r=proc.run(p,mem,1);total+=r.cpu.retired;
        if(gcm){
            const auto& g=proc.gcm_init_probe();REQUIRE(g && r.cpu.reason==Stop::unhandled_import);
            REQUIRE(r.cpu.detail==0x15bae46b && mem.read(0x30be0,4)==output_before);
            REQUIRE(g->output==0x30be0 && g->command_bytes==0x10000 && g->io_bytes==0x100000 && g->io_address==0x30100000);
            REQUIRE(g->output32_writable && g->window32 && g->io_address_1m && g->io_size_1m && g->command_within_io && g->io_readable && g->io_writable);
        }
        if(alloc){
            REQUIRE(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.pc==pc+4 && p.gpr[3]==0);
            REQUIRE(mem.read(out,4)==0x30000000 && mem.user_memory_size().available==0x400000-bytes);
            ++allocations;
        }
        if(r.cpu.reason!=Stop::budget)break;
        REQUIRE(r.cpu.retired==1);
    }
    REQUIRE(allocations==1 && write_calls==(basic?1u:0u));
    REQUIRE(gcm_calls==(basic?0u:1u) && r.cpu.pc==(basic?0x10af0u:0x1ff0008u) && r.cpu.opcode==0x44000002u);
    REQUIRE(total==(basic?4158u:3917u) && proc.import_calls()==(basic?22u:23u));
    REQUIRE(r.cpu.reason==(basic?Stop::unhandled_syscall:Stop::unhandled_import));
    std::string output;for(auto event:proc.tty()){REQUIRE(event.channel==0);output.push_back(static_cast<char>(event.value));}
    REQUIRE(output==(basic?"Hello World!\n":""));
    std::cout<<guest<<" sc348 requested="<<bytes<<" address=0x30000000 available="<<mem.user_memory_size().available
             <<" gcm_unimplemented="<<gcm_calls<<" sc403="<<write_calls<<" tty0_bytes="<<output.size()<<" retired="<<total<<" stop="<<name(r.cpu.reason)<<"\n";
    return 0; // the probe passed; neither guest exited.
} catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
