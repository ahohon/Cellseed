#include "cellseed/gcm_user_fifo.hpp"
#include "cellseed/elf.hpp"
#include "cellseed/prx_import.hpp"
#include <bit>
#include <ostream>

namespace cellseed {
namespace {
constexpr std::uint32_t io_size=1u<<20, cmd_size=1u<<16, set_ref=0x00040050;
const char* label(FifoStatus s){
    switch(s){
    case FifoStatus::ready:return "ready";
    case FifoStatus::invalid_window:return "invalid-window";
    case FifoStatus::control_write:return "device-owned-control-write";
    case FifoStatus::put_range:return "put-range";
    case FifoStatus::partial_packet:return "partial-packet";
    case FifoStatus::unsupported_packet:return "unsupported-packet";
    }
    return "invalid";
}
}
FifoPoll consume_user_fifo(Memory& m,UserFifoWindow w,UserFifoState& s){
    const std::uint64_t a=w.io,c=w.control,n=w.bytes;
    if(!a || !c || ((a|n|c)&3) || n<8 || n>cmd_size || a+n>(std::uint64_t{1}<<32) ||
        c+12>(std::uint64_t{1}<<32) || (a<c+12 && c<a+n) || !m.valid_output(c,4) ||
        m.data_prefix(c,12,true)!=12 || m.data_prefix(c,12,false)!=12 ||
        !m.covers(a,n) || s.get>n-4 || (s.get&3)) return {FifoStatus::invalid_window};
    if(m.read(c+4,4)!=s.get || m.read(c+8,4)!=s.ref) return {FifoStatus::control_write};
    const auto put=static_cast<std::uint32_t>(m.read(c,4));
    // END is the reserved last word. As in PSL1GHT's user-context check,
    // a producer can advance CURRENT to END but not beyond it.
    if((put&3) || put<s.get || put>n-4) return {FifoStatus::put_range,put};
    if(put==s.get) return {FifoStatus::ready};
    const auto extent=put-s.get;
    if(m.data_prefix(a+s.get,extent,false)!=extent) return {FifoStatus::invalid_window};
    auto next=s;
    while(next.get<put) {
        const auto i=next.get;
        const auto op=static_cast<std::uint32_t>(m.read(a+i,4));
        if(!op){++next.nops;next.get+=4;continue;}
        if(op!=set_ref) return {FifoStatus::unsupported_packet,i,op};
        if(put-i<8) return {FifoStatus::partial_packet,i,op};
        next.ref=static_cast<std::uint32_t>(m.read(a+i+4,4));
        ++next.packets;
        next.get+=8;
    }
    ++next.publishes;
    m.write(c+8,4,next.ref);m.write(c+4,4,next.get);s=next;
    return {FifoStatus::ready};
}

int run_gcm_user_fixture(std::span<const std::uint8_t> data,std::uint64_t budget,std::ostream& out,std::ostream& errors){
    // No OS/guest free syscall is admitted to this private address space.
    // The device and its mapping cannot outlive or alias the Memory they use.
    if(!budget || budget>5'000'000){errors<<"invalid user FIFO instruction budget\n";return 1;}
    Memory m(32u<<20);Ppu p;PrxImports imports;
    auto elf=load_elf(data,m);
    if(!elf){errors<<elf.error<<'\n';return 1;}
    auto err=imports.bind(data,m);
    if(!err.empty()){errors<<"imports: "<<err<<'\n';return 1;}
    const auto io=m.allocate_pages(io_size,io_size);
    const auto ctx=m.allocate_pages(0x10000,0x10000);
    if(!io || !ctx){errors<<"cannot reserve bounded user FIFO\n";return 1;}
    const auto ctrl=ctx+0x40; // separate test addresses; not asserted PS3 MMIO addresses
    m.write(ctx,4,io);m.write(ctx+4,4,io+cmd_size-4);m.write(ctx+8,4,io);m.write(ctx+12,4,0);
    m.write(ctrl,4,0);m.write(ctrl+4,4,0);m.write(ctrl+8,4,UINT32_MAX);
    p.pc=elf.entry;p.gpr[2]=elf.toc;p.gpr[11]=elf.environment;p.gpr[3]=ctx;
    UserFifoState state;std::uint64_t retired=0,calls=0;
    out<<"gcm.profile=user-fifo-fixture default_init=0 io=0x"<<std::hex<<io<<" io_bytes=0x"<<io_size
       <<" cmd_bytes=0x"<<cmd_size<<" ctx=0x"<<ctx<<" ctrl=0x"<<ctrl<<std::dec<<'\n';
    auto done=[&](std::string_view why,const Result& r,int rc){
        out<<"stop="<<why<<" pc=0x"<<std::hex<<r.pc<<" opcode=0x"<<r.opcode<<std::dec<<" retired="<<retired<<'\n'
           <<"gcm.fifo.get=0x"<<std::hex<<state.get<<" ref=0x"<<state.ref<<std::dec<<" set_ref_packets="<<state.packets
           <<" nops="<<state.nops<<" publishes="<<state.publishes<<" prx.calls="<<calls<<'\n';
        return rc;
    };
    while(retired<budget){
        auto r=p.step(m);retired+=r.retired;
        if(r.reason==Stop::syscall){
            if(const auto* imp=imports.at_trap(r.pc)){
                ++calls;
                if(imp->library!="cellGcmSys" || (imp->nid!=0x21ac3697 && imp->nid!=0xa547adde)){
                    out<<"prx.unhandled="<<imp->library<<":0x"<<std::hex<<imp->nid<<std::dec<<'\n';
                    return done("unhandled-import",r,1);
                }
                if(imp->nid==0xa547adde) p.gpr[3]=ctrl;
                else{
                    const auto ea=p.gpr[3],dst=p.gpr[4];
                    // No local VRAM / second mapping in this explicit test profile.
                    if(ea<io || ea-io>=io_size) return done("unmapped-io-ea",r,1);
                    if(!m.valid_output(dst,4)) return done("memory-fault",r,1);
                    if(dst>=ctrl && dst<ctrl+12) return done("control-alias",r,1);
                    m.write(dst,4,ea-io);p.gpr[3]=0;
                }
            }else if(p.gpr[11]==3){
                const auto rc=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(p.gpr[3]));
                out<<"lv2.exit_status="<<rc<<'\n';return done("guest-exit",r,rc==0?0:1);
            }else{
                out<<"lv2.unhandled_id="<<p.gpr[11]<<'\n';return done("unhandled-syscall",r,1);
            }
        }else if(r.reason!=Stop::running){return done(name(r.reason),r,1);}
        const auto res=consume_user_fifo(m,{io,cmd_size,ctrl},state);
        if(res.status!=FifoStatus::ready) {
            out<<"gcm.fault="<<label(res.status)<<" offset=0x"<<std::hex<<res.offset<<" header=0x"<<res.header<<std::dec<<'\n';
            return done("gcm-fifo-fault",r,1);
        }
    }
    return done("budget",{Stop::budget,retired,p.pc,0},1);
}
}
