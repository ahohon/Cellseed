#include "cellseed/ram_output.hpp"
#include <bit>
#include <ostream>
namespace cellseed {
namespace{
constexpr std::uint32_t fault=0x8001000d,badfd=0x8001002a;
constexpr std::uint64_t rc(std::uint32_t e){
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int32_t>(e)));
}
}
Stop RamOutput::syscall(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    auto ret=[&](std::uint32_t status){p.gpr[3]=rc(status);return Stop::running;};
    if(number==801){
        const auto src=p.gpr[3],flags=p.gpr[4],dst=p.gpr[5],mode=p.gpr[6];
        // Inspect only the bounded string, never interpret a guest string as a host path.
        constexpr unsigned path_limit=256;
        const auto accessible=m.data_prefix(src,path_limit,false);
        const auto n=m.nul_within(src,accessible);
        if(!n)return accessible==path_limit ? Stop::model_limit : ret(fault);
        if(*n!=path.size())return Stop::model_limit;
        for(std::size_t i=0;i<path.size();++i)
            if(m.read(src+i,1)!=static_cast<unsigned char>(path[i]))return Stop::model_limit;
        // Exact observed flags WRONLY | CREAT | TRUNC, ordinary mode 0666, no extended args.
        if(flags!=0x241 || mode!=0666 || p.gpr[7] || p.gpr[8])return Stop::model_limit;
        if(!m.valid_output(dst,4))return ret(fault);
        if(live_)return Stop::model_limit; // not a fabricated OS fd exhaustion error
        // New or reopened regular file. Old bytes past the new EOF are inaccessible.
        m.write(dst,4,3);
        size_=0;exists_=true;live_=true;++opens_;return ret(0);
    }
    if(number==803){
        const auto fd=p.gpr[3],src=p.gpr[4],n=p.gpr[5],dst=p.gpr[6];
        if(!m.valid_output(dst,8))return ret(fault);
        if(!src){m.write(dst,8,0);return ret(fault);}
        if(src>UINT32_MAX)return ret(fault); // out-of-profile address, even for zero length
        if(fd!=3 || !live_){m.write(dst,8,0);return ret(badfd);}
        if(n>capacity-size_)return Stop::model_limit; // never a partial file or a made-up PS3 errno
        // For zero length a non-null buffer is not dereferenced.
        if(n && m.data_prefix(src,n,false)!=n)return ret(fault);
        // No concurrent guest or native alias. Snapshot all source bytes before nwrite,
        // which may legitimately overlap the guest source. Size is committed only at end.
        const auto length=static_cast<std::size_t>(n);
        for(std::size_t i=0;i<length;++i)content_[size_+i]=static_cast<std::uint8_t>(m.read(src+i,1));
        m.write(dst,8,n);size_+=length;++writes_;return ret(0);
    }
    if(number==804){
        if(p.gpr[3]!=3 || !live_)return ret(badfd);
        live_=false;++closes_;return ret(0);
    }
    return Stop::unhandled_syscall;
}
void RamOutput::print_capture(std::ostream& out, bool include_data) const {
    // Deliberately separate from guest TTY; no guest byte is a host control character.
    out<<"lv2.ramfs.path=/app_home/output.txt exists="<<exists_<<" open="<<live_
       <<" bytes="<<size_<<" opens="<<opens_<<" writes="<<writes_<<" closes="<<closes_<<'\n';
    if(exists_ && include_data){
        constexpr char hex[]="0123456789abcdef";
        out<<"lv2.ramfs.data_hex=";
        for(auto c:bytes())out<<hex[c>>4]<<hex[c&15];
        out<<'\n';
    }
}
}
