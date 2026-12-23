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
Stop RamOutput::syscall(std::uint64_t number,Ppu& p,Memory& m,std::uint64_t virtual_us,bool admitted_mapped_source) noexcept {
    // These are seconds on the emulator's deterministic private virtual clock,
    // never host filesystem metadata or wall-clock timestamps.
    const auto seconds=virtual_us/1000000;
    auto ret=[&](std::uint32_t status){p.gpr[3]=rc(status);return Stop::running;};
    if(number==801){
        const auto src=p.gpr[3],flags=p.gpr[4],dst=p.gpr[5],mode=p.gpr[6];
        // Inspect only the bounded string, never interpret a guest string as a host path.
        constexpr unsigned path_limit=256;
        const auto accessible=m.data_prefix(src,path_limit,false);
        const auto n=m.nul_within(src,accessible);
        if(!n)return accessible==path_limit ? Stop::model_limit : ret(fault);
        const auto expected=path();
        if(*n!=expected.size())return Stop::model_limit;
        for(std::size_t i=0;i<expected.size();++i)
            if(m.read(src+i,1)!=static_cast<unsigned char>(expected[i]))return Stop::model_limit;
        // Only the two separately selected exact observed profiles.
        const bool append=profile_==Profile::rsxtimestamp_append;
        if(flags!=(append?0x441u:0x241u) || mode!=(append?0644u:0666u) || p.gpr[7] || p.gpr[8])return Stop::model_limit;
        if(append && (dst<m.main_stack_begin() || dst>Memory::stack_end-4))return Stop::model_limit;
        if(!m.valid_output(dst,4))return ret(fault);
        if(live_)return Stop::model_limit; // not a fabricated OS fd exhaustion error
        // New or reopened regular file. Old bytes past the new EOF are inaccessible.
        m.write(dst,4,3);
        if(!append)size_=0;
        if(!exists_){mode_=static_cast<uint32_t>(mode);if(virtual_fstat_)atime_=mtime_=ctime_=seconds;}
        else if(!append && virtual_fstat_)mtime_=ctime_=seconds;
        exists_=true;live_=true;position_=0;++opens_;return ret(0);
    }
    if(number==834){
        if(!virtual_chmod_)return Stop::unhandled_syscall;
        if(!exists_ || !live_ || p.gpr[4]!=0644)return Stop::model_limit;
        const auto src=p.gpr[3],accessible=m.data_prefix(src,256,false);
        const auto n=m.nul_within(src,accessible);
        if(!n)return accessible==256 ? Stop::model_limit : ret(fault);
        const auto expected=path();
        if(*n!=expected.size())return Stop::model_limit;
        for(std::size_t i=0;i<expected.size();++i)
            if(m.read(src+i,1)!=static_cast<unsigned char>(expected[i]))return Stop::model_limit;
        // Exact already-created process-private file metadata only.
        mode_=0644;if(virtual_fstat_)ctime_=seconds;++chmods_;return ret(0);
    }
    if(number==803){
        const auto fd=p.gpr[3],src=p.gpr[4],n=p.gpr[5],dst=p.gpr[6];
        if(!m.valid_output(dst,8))return ret(fault);
        if(!src){m.write(dst,8,0);return ret(fault);}
        if(src>UINT32_MAX)return ret(fault); // out-of-profile address, even for zero length
        if(fd!=3 || !live_){m.write(dst,8,0);return ret(badfd);}
        if(n>capacity-size_)return Stop::model_limit; // never a partial file or a made-up PS3 errno
        // For zero length a non-null buffer is not dereferenced.
        // The LV2 caller must have independently admitted the sole owned
        // mapped source and ordinary main-stack count output; independently
        // retain profile and complete-span checks here. No other operation
        // gains mapped permission and no guest address is a host path.
        const bool mapped_read=admitted_mapped_source && profile_==Profile::rsxtimestamp_append &&
            m.mmapper_mapped() && n && src>=Memory::mmapper_map_base && src-Memory::mmapper_map_base<m.mmapper_backing_size() &&
            n<=m.mmapper_backing_size()-(src-Memory::mmapper_map_base) && m.covers(src,n) &&
            dst>=m.main_stack_begin() && dst<=Memory::stack_end-8 && m.data_prefix(dst,8,true)==8;
        if(n && !mapped_read && m.data_prefix(src,n,false)!=n)return ret(fault);
        // No concurrent guest or native alias. Snapshot all source bytes before nwrite,
        // which may legitimately overlap the guest source. Size is committed only at end.
        const auto length=static_cast<std::size_t>(n);
        for(std::size_t i=0;i<length;++i)content_[size_+i]=static_cast<std::uint8_t>(m.read(src+i,1));
        m.write(dst,8,n);size_+=length;
        // The modeled append descriptor always writes at the actual EOF, independent
        // of the current cursor. A zero-byte call does not reposition it.
        if(length && virtual_lseek_)position_=size_;
        if(length && virtual_fstat_)mtime_=ctime_=seconds;
        ++writes_;return ret(0);
    }
    if(number==809){
        if(!virtual_fstat_)return Stop::unhandled_syscall;
        if(p.gpr[3]!=3 || !exists_ || !live_)return ret(badfd);
        // Exact observed outgoing sysFSStat on the admitted main stack. The ABI
        // is 52 big-endian bytes with packed 64-bit fields at offset 12 onward.
        // Validate ALL output words before making any change. Never accept a
        // generic mapped/TLS/host span or expand ordinary HLE output permission.
        constexpr std::uint64_t dst_observed=0xd0100700;
        constexpr unsigned span=52;
        const auto dst=p.gpr[4];
        if(dst!=dst_observed)return Stop::model_limit;
        if(dst<m.main_stack_begin() || dst>Memory::stack_end-span || m.data_prefix(dst,span,true)!=span)return ret(fault);
        for(unsigned offset=0;offset<span;offset+=4)if(!m.valid_output(dst+offset,4))return ret(fault);
        constexpr std::uint32_t regular_file=0100000,virtual_uid=0,virtual_gid=0,virtual_block_size=4096;
        m.write(dst,4,regular_file|mode_);m.write(dst+4,4,virtual_uid);m.write(dst+8,4,virtual_gid);
        // Use 4-byte transactions because 64-bit fields are only 4-aligned.
        const auto put64=[&](unsigned offset,std::uint64_t value){m.write(dst+offset,4,value>>32);m.write(dst+offset+4,4,value&0xffffffffull);};
        put64(12,atime_);put64(20,mtime_);put64(28,ctime_);put64(36,size_);put64(44,virtual_block_size);
        ++fstats_;return ret(0);
    }
    if(number==818){
        if(!virtual_lseek_)return Stop::unhandled_syscall;
        if(p.gpr[3]!=3 || !exists_ || !live_)return ret(badfd);
        // Exact SEEK_END+0 on the private append descriptor, observed outgoing
        // 64-bit position word in the admitted main stack. Reject all other
        // offsets, whence values and destinations before modifying the cursor.
        const auto dst=p.gpr[6];
        constexpr std::uint64_t dst_observed=0xd01007c0;
        if(p.gpr[4] || p.gpr[5]!=2 || dst!=dst_observed)return Stop::model_limit;
        if(dst<m.main_stack_begin() || dst>Memory::stack_end-8 || m.data_prefix(dst,8,true)!=8 || !m.valid_output(dst,8))return ret(fault);
        m.write(dst,8,size_);position_=size_;++seeks_;return ret(0);
    }
    if(number==804){
        if(p.gpr[3]!=3 || !live_)return ret(badfd);
        live_=false;position_=0;++closes_;return ret(0);
    }
    return Stop::unhandled_syscall;
}
void RamOutput::print_capture(std::ostream& out, bool include_data) const {
    // Deliberately separate from guest TTY; no guest byte is a host control character.
    out<<"lv2.ramfs.path="<<path()<<" exists="<<exists_<<" open="<<live_
       <<" bytes="<<size_<<" opens="<<opens_<<" writes="<<writes_<<" closes="<<closes_<<'\n';
    if(exists_ && include_data){
        constexpr char hex[]="0123456789abcdef";
        out<<"lv2.ramfs.data_hex=";
        for(auto c:bytes())out<<hex[c>>4]<<hex[c&15];
        out<<'\n';
    }
}
}
