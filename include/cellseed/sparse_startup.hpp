#pragma once

#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace cellseed {
// Shared exact 0.82 observer setup, deliberately does not enable later
// mapped-object, RAMFS, TLS mutex, worker, or renderer profiles.
// This helper assumes the caller has already checked fixture identity;
// load_elf must have admitted the existing explicit sparse profile.
inline std::string prepare_sparse_startup_082(std::span<const std::uint8_t> data,
    const ElfResult& image,Memory& memory,Lv2Process& process,Ppu& p,std::string_view filename) {
    if(!image || !image.tls || !memory.has_sparse_image() || data.size()<32)
        return "expected a validated sparse CELL_LV2 image";
    if(!memory.enable_large_user_arena() || !process.enable_rsx_clear_state() ||
       !process.enable_sparse_spinlock_initialize() || !process.enable_mmapper_address_reservation() ||
       !process.enable_sparse_spinlock_lock() || !process.enable_sparse_spinlock_unlock() ||
       !process.enable_mmapper_memory_object())return "0.82 sparse startup profile unavailable";
    if(auto error=process.imports().bind(data,memory,true);!error.empty())return "imports: "+error;
    p.pc=image.entry;p.gpr[2]=image.toc;
    // Match the previously verified compact descriptor startup observer.
    p.gpr[11]=0;
    for(unsigned i=24;i<32;++i)p.gpr[11]=(p.gpr[11]<<8)|data[i];
    p.gpr[7]=CellTls::thread;p.gpr[8]=image.tls->va;p.gpr[9]=image.tls->filesz;
    p.gpr[10]=image.tls->memsz;p.gpr[12]=0x100000;
    if(!memory.map_main_stack())return "cannot map main PPU stack";
    p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{filename};
    if(filename.empty() || !install_entry_arguments(p,memory,args,{}))return "cannot install compact process arguments";
    if(!process.prepare_sparse_main_tls(p,memory,image))return "cannot prepare validated sparse main TLS";
    return {};
}
} // namespace cellseed
