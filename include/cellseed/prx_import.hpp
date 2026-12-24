#pragma once
#include "cellseed/cpu.hpp"
#include <string>

namespace cellseed {
enum class PrxKind { unsupported, clock, copy, move, length, lwmutex_create, lwmutex_lock, lwmutex_unlock, on_exitspawn, on_Exitspawn, thread_id, lwmutex_destroy, process_exit, video_resolution };
struct PrxImport {
    std::string library;
    std::uint32_t nid, slot;
    [[nodiscard]] bool lwcond_reference() const noexcept {
        return library=="sysPrxForUser" && (nid==0xda0eb71a || nid==0x1c9a942c ||
            nid==0xef87a695 || nid==0xe9a1bd84 || nid==0x2a6d9d51);
    }
    [[nodiscard]] bool pad_info() const noexcept {return library=="sys_io" && nid==0x3aaad464;}
    [[nodiscard]] bool pad_init() const noexcept {
        return library=="sys_io" && nid==0x1cf98800;
    }
    [[nodiscard]] bool mmapper_allocate_memory() const noexcept {
        return library=="sysPrxForUser" && nid==0xb257540b;
    }
    [[nodiscard]] bool sparse_spinlock_unlock() const noexcept {
        return library=="sysPrxForUser" && nid==0x5267cb35;
    }
    [[nodiscard]] bool sparse_spinlock_lock() const noexcept {
        return library=="sysPrxForUser" && nid==0xa285139d;
    }
    [[nodiscard]] bool sparse_spinlock_initialize() const noexcept {
        return library=="sysPrxForUser" && nid==0x8c2bb498;
    }
    [[nodiscard]] bool initialize_tls() const noexcept {
        return library=="sysPrxForUser" && nid==0x744680a2;
    }
    [[nodiscard]] PrxKind kind() const noexcept {
        if (library=="cellSysutil" && nid==0xe558748d) return PrxKind::video_resolution;
        if (library!="sysPrxForUser") return PrxKind::unsupported;
        switch (nid) {
        case 0xe6f2c1e7: return PrxKind::process_exit;
        case 0x350d454e: return PrxKind::thread_id;
        case 0xc3476d0c: return PrxKind::lwmutex_destroy;
        case 0x2c847572: return PrxKind::on_exitspawn;
        case 0x96328741: return PrxKind::on_Exitspawn;
        case 0x1573dc3f: return PrxKind::lwmutex_lock;
        case 0x1bc200f4: return PrxKind::lwmutex_unlock;
        case 0x2f85c0ef: return PrxKind::lwmutex_create;
        case 0x8461e528: return PrxKind::clock;
        case 0x6bf66ea7: return PrxKind::copy;
        case 0x27427742: return PrxKind::move;
        case 0x2d36462b: return PrxKind::length;
        default: return PrxKind::unsupported;
        }
    }
    [[nodiscard]] bool gcm_graphics_handler() const noexcept {return library=="cellGcmSys" && nid==0xd01b570d;}
    [[nodiscard]] bool gcm_label_address() const noexcept {return library=="cellGcmSys" && nid==0xf80196c1;}
    [[nodiscard]] bool gcm_first_segment() const noexcept {
        return library=="cellGcmSys" && (nid==0x15bae46b || nid==0x21ac3697 || nid==0xa547adde || nid==0xe315a0b2);
    }
    [[nodiscard]] bool gcm_flip_handler() const noexcept {return library=="cellGcmSys" && nid==0xa41ef7e8;}
    [[nodiscard]] bool gcm_bind_tile() const noexcept {return library=="cellGcmSys" && nid==0x4524cccd;}
    [[nodiscard]] bool gcm_tile_info() const noexcept {return library=="cellGcmSys" && nid==0xbd100dbc;}
    [[nodiscard]] bool gcm_tiled_pitch() const noexcept {return library=="cellGcmSys" && nid==0x055bd74d;}
    [[nodiscard]] bool gcm_debug_output() const noexcept {return library=="cellGcmSys" && nid==0x51c9d62b;}
    [[nodiscard]] bool gcm_timestamp() const noexcept {return library=="cellGcmSys" && nid==0x5a41c10f;}
    [[nodiscard]] bool gcm_wait_flip() const noexcept {return library=="cellGcmSys" && nid==0x983fb9aa;}
    [[nodiscard]] bool gcm_sdk_flip() const noexcept {return library=="cellGcmSys" && nid==0xdc09357e;}
    [[nodiscard]] bool flip_append() const noexcept {return library=="cellGcmSys" && nid==0x21397818;}
    [[nodiscard]] bool flip_waiting() const noexcept {return library=="cellGcmSys" && (nid==0xb2e761d4 || nid==0x72a577ce);}
    [[nodiscard]] bool sysutil_poll() const noexcept {return library=="cellSysutil" && nid==0x189a74da;}
    [[nodiscard]] bool sysutil_registry() const noexcept {return library=="cellSysutil" && (nid==0x9d98afa0 || nid==0x02ff3c1b);}
    [[nodiscard]] bool display_setup() const noexcept {return library=="cellGcmSys" && (nid==0x4ae8d215 || nid==0xa53d12ae);}
    [[nodiscard]] bool virtual_video() const noexcept {return library=="cellSysutil" && (nid==0x887572d5 || nid==0x0bae8772 || nid==0x15b0b0cd);}
    [[nodiscard]] bool thread_exit_wrapper() const noexcept {return library=="sysPrxForUser" && nid==0xaff080a4;}
    [[nodiscard]] bool virtual_time() const noexcept { return kind()==PrxKind::clock; }
};
class PrxImports {
    bool initialized_=false;
    std::uint32_t producer_sdk_=0;
    std::vector<PrxImport> entries_;
    std::vector<GuestRange> file_exec_; // validated PF_X file bytes in one imported guest image
    struct ModuleOpd32 {std::uint32_t descriptor,entry,toc;};
    bool module_opd_validation_=false;
    std::vector<ModuleOpd32> module_opds_; // original paired OPD64/OPD32 in non-executable file data
public:
    // Reserved only in this opt-in profile, never a PS3 address promise.
    static constexpr std::uint32_t arena=0x1ff0000, capacity=4096, stride=16;
    // After ELF load, validate ALL metadata, slots and scratch space before writing.
    // On failure neither the new bindings nor guest bytes are committed.
    [[nodiscard]] std::string bind(std::span<const std::uint8_t> elf, Memory& mem, bool compact_main=false);
    [[nodiscard]] bool callback_target(std::uint64_t entry) const noexcept;
    [[nodiscard]] bool enable_module_opd_validation() noexcept {
        if(initialized_ || module_opd_validation_)return false;
        module_opd_validation_=true;return true;
    }
    [[nodiscard]] bool callback_module_descriptor(std::uint64_t desc,std::uint64_t entry,std::uint64_t toc) const noexcept;
    [[nodiscard]] const PrxImport* at_trap(std::uint64_t pc) const noexcept;
    [[nodiscard]] std::size_t count() const noexcept { return entries_.size(); }
    [[nodiscard]] std::size_t known_count(bool cell_thread=false,bool gcm_first_segment=false,bool virtual_video=false,bool display_setup=false,bool sysutil_registry=false,bool sysutil_poll=false,bool flip_waiting=false,bool flip_append=false) const noexcept;
    [[nodiscard]] std::size_t thread_pair_known_count(bool sync_services=false,bool exit_wrapper=false) const noexcept;
    [[nodiscard]] std::uint32_t producer_sdk() const noexcept {return producer_sdk_;}
    // Reserved arena is disjoint from all validated ELF segments.
    [[nodiscard]] std::optional<std::uint32_t> spare_slot() const noexcept {
        if(!initialized_ || entries_.size()>=capacity)return {};
        return arena+static_cast<std::uint32_t>(entries_.size())*stride;
    }
};
}
