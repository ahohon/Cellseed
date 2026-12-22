#pragma once
#include "cellseed/cpu.hpp"
namespace cellseed {
// Read-only snapshot for an otherwise unimplemented GCM init import. These
// are measured properties, not a success code or an initialized RSX context.
struct GcmInitProbe {
    std::uint64_t output,command_bytes,io_bytes,io_address;
    bool output32_writable,window32,io_address_1m,io_size_1m,command_within_io,io_readable,io_writable;
};
[[nodiscard]] inline GcmInitProbe inspect_gcm_init(const Ppu& p,const Memory& m) noexcept {
    const auto out=p.gpr[3],cmd=p.gpr[4],size=p.gpr[5],ea=p.gpr[6];
    const bool window=ea && ea<=UINT32_MAX && size && size<=UINT32_MAX && size<=(std::uint64_t{1}<<32)-ea;
    constexpr std::uint64_t mask=(1u<<20)-1;
    return {out,cmd,size,ea,m.valid_output(out,4),window,ea && ea<=UINT32_MAX && !(ea&mask),
            size && size<=UINT32_MAX && !(size&mask),cmd && cmd<=UINT32_MAX && size<=UINT32_MAX && cmd<=size,
            window && m.data_prefix(ea,size,false)==size,window && m.data_prefix(ea,size,true)==size};
}
}
