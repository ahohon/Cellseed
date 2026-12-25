#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace cellseed {
namespace {
constexpr std::uint32_t invalid = 0x80010002, no_mem = 0x80010004,
                        bad_ptr = 0x8001000d, bad_align = 0x80010010;
constexpr std::uint64_t signed_result(std::uint32_t code) {
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int32_t>(code)));
}
}
bool install_entry_arguments(Ppu& p,Memory& m,std::span<const std::string_view> args,
                             std::span<const std::string_view> env) {
    constexpr std::size_t limit=4096, max_entries=32;
    const auto align16=[](std::size_t n){return (n+15)&~std::size_t{15};};
    if(p.gpr[1]!=Memory::initial_sp || args.size()>max_entries || env.size()>max_entries) return false;
    const auto slots=align16((args.size()+env.size()+2)*8);
    auto bytes=slots;
    for(const auto list:{args,env}) for(const auto str:list) {
        if(str.size()>1024 || str.find('\0')!=std::string_view::npos) return false;
        const auto n=align16(str.size()+1);
        if(n>limit-bytes) return false;
        bytes+=n;
    }
    const auto base=Memory::stack_end-bytes;
    if(base<Memory::stack_begin+112 || !m.covers(base-112,bytes+112)) return false;
    // Stage both BE-u64 pointer arrays, terminators, padding and raw string bytes
    // before a single guest memory commit. The guest CRT can compact these in place.
    constexpr std::size_t frame=112;
    std::array<std::uint8_t,frame+limit> staged{};
    auto block=std::span<std::uint8_t>(staged).subspan(frame);
    std::size_t next_string=slots, next_slot=0;
    for(const auto list:{args,env}) {
        for(const auto str:list) {
            const std::uint64_t va=base+next_string;
            for(unsigned k=0;k<8;++k)
                block[next_slot+k]=static_cast<std::uint8_t>(va>>(8*(7-k)));
            for(char c:str) block[next_string++]=static_cast<std::uint8_t>(c);
            next_string=align16(next_string+1); // zero terminator + aligned padding
            next_slot+=8;
        }
        next_slot+=8; // explicit all-zero terminator in the staged array
    }
    m.copy(base-frame,std::span<const std::uint8_t>(staged).first(frame+bytes));
    p.gpr[1]=base-112; p.gpr[3]=args.size(); p.gpr[4]=base;
    p.gpr[5]=base+(args.size()+1)*8; p.gpr[6]=env.size();
    return true;
}
Stop Lv2Process::event_flag_syscall(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    if(main_memory_!=&m || (main_cpu_!=&p &&
       !(thread_pair_ && thread_pair_->event_queues && thread_pair_->admitted_child(p))))
        return Stop::model_limit;
    constexpr std::uint32_t esrch=0x80010005;
    auto ret=[&](std::uint32_t status){p.gpr[3]=signed_result(status);return Stop::running;};
    if(number==82){ // sys_event_flag_create(u32* id, const attr*, u64 initial)
        const auto out=p.gpr[3],attr=p.gpr[4],initial=p.gpr[5];
        if(!m.valid_output(out,4) || !attr || (attr&7) || m.data_prefix(attr,32,false)!=32)return ret(bad_ptr);
        // Snapshot BE fields before any write (output may alias the attr).
        const auto protocol=static_cast<std::uint32_t>(m.read(attr,4));
        const auto share=m.read(attr+4,4),key=m.read(attr+8,8),flags=m.read(attr+16,4);
        const auto type=static_cast<std::uint32_t>(m.read(attr+20,4));
        const auto name=m.read(attr+24,8);
        if((protocol!=1 && protocol!=2) || (type!=0x10000 && type!=0x20000) ||
            (share!=0x100 && share!=0x200))return ret(invalid);
        // Only the observed private zero-key/flags profile. Do not model IPC,
        // unsupported options, or claim a real LV2 exhaustion error at our cap.
        if(share!=0x200 || key || flags || event_flag_count_==event_flag_limit || event_flag_generation_==0xffffff)
            return Stop::model_limit;
        const auto id=0x98000000u+(++event_flag_generation_);
        m.write(out,4,id);
        event_flags_[event_flag_count_++]={id,protocol,type,name,initial};
        ++event_flag_stats_.creates;return ret(0);
    }
    const auto id=p.gpr[3];
    if(id>UINT32_MAX)return Stop::model_limit;
    auto first=event_flags_.begin(),last=first+static_cast<std::ptrdiff_t>(event_flag_count_);
    auto present=std::find_if(first,last,[&](const auto& f){return f.id==id;});
    if(number==85 || number==86){
        // This profile has no queued waiters. Validate before mutating anything.
        const auto mask=p.gpr[4], out=p.gpr[6];
        const auto mode=static_cast<std::uint32_t>(p.gpr[5]);
        if(out && !m.valid_output(out,8))return ret(bad_ptr);
        auto error=[&](std::uint32_t code){if(out)m.write(out,8,0);return ret(code);};
        const auto condition=mode&15u, clear_mode=mode&~15u;
        if((condition!=1 && condition!=2) || (clear_mode!=0 && clear_mode!=16 && clear_mode!=32))
            return error(invalid);
        if(present==last)return error(esrch);
        const auto before=present->pattern;
        const bool satisfied=condition==1 ? (before&mask)==mask : (before&mask)!=0;
        if(!satisfied){
            if(number==85){
                // Only a finite deadline in the isolated single-PPU private
                // flag profile. No signal-producing second thread or device.
                const auto timeout=p.gpr[7];
                if(!event_flag_timed_ || !timeout || timeout>event_timeout_limit_us ||
                    timeout>UINT64_MAX-clock_us_ || rsx_context_ || blocked_ || pending_flag_wait_)
                    return Stop::model_limit;
                // Result and return registers remain untouched while sleeping.
                pending_flag_wait_=PendingFlagWait{id,before,out,p.pc};
                wake_us_=clock_us_+timeout;++event_flag_stats_.timed_waits;
                return Stop::timer_wait;
            }
            ++event_flag_stats_.trywait_busy;return error(0x8001000a);
        }
        if(out)m.write(out,8,before);
        if(clear_mode==16)present->pattern=before&~mask;
        else if(clear_mode==32)present->pattern=0;
        if(number==85)++event_flag_stats_.waits;else ++event_flag_stats_.trywaits;
        return ret(0);
    }
    if(number==132){
        // No independently runnable CPU, SPU or device can own a waiter in
        // this profile. A finite wait suspends this very CPU until its deadline;
        // it cannot reach this syscall while that pending state exists.
        if(blocked_ || pending_flag_wait_ || rsx_context_)return Stop::model_limit;
        const auto count=p.gpr[4];
        if(count && !m.valid_output(count,4))return ret(bad_ptr);
        if(count)m.write(count,4,0);
        if(present==last)return ret(esrch);
        ++event_flag_stats_.cancels;return ret(0);
    }
    if(number==139){ // get: invalid live ID returns ESRCH (zero valid output).
        const auto out=p.gpr[4];
        if(out && !m.valid_output(out,8))return ret(bad_ptr);
        if(present==last){if(out)m.write(out,8,0);return ret(esrch);}
        if(!out)return ret(bad_ptr);
        m.write(out,8,present->pattern);++event_flag_stats_.gets;return ret(0);
    }
    if(present==last)return ret(esrch);
    switch(number){
    case 83: // no waiters exist in this profile, so destruction frees only this ID
        *present=*(last-1);*(last-1)={};--event_flag_count_;
        ++event_flag_stats_.destroys;return ret(0);
    case 87: present->pattern|=p.gpr[4];++event_flag_stats_.sets;return ret(0);
    case 118: present->pattern&=p.gpr[4];++event_flag_stats_.clears;return ret(0);
    default:return Stop::unhandled_syscall;
    }
}
void Lv2Process::close_event_flags() noexcept {
    event_flag_stats_.reaped+=event_flag_count_;
    event_flags_.fill({});event_flag_count_=0;
}

Stop Lv2Process::mmapper_search_map(Ppu& p,Memory& m) noexcept {
    if(mmapper_teardown_started_)return Stop::model_limit;
    // PSL1GHT raw 337: reservation EA, object ID, flags, u32*.
    // Model only the first RW 1MiB backing in the observed 256MiB VA reservation.
    constexpr auto base=Memory::mmapper_map_base,size=Memory::mmapper_object_bytes;
    const auto out=p.gpr[6];
    if(second_mmapper_search_map_enabled_ && second_mmapper_object_ && p.gpr[4]==second_mmapper_object_->id){
        const auto& obj=*second_mmapper_object_;
        if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
           p.gpr[13]!=Memory::initial_tls_tp || !m.sparse_initial_tls_active() ||
           !mmapper_address_reservation_ || !mmapper_memory_object_ || !m.mmapper_mapped() ||
           m.second_mmapper_map_base() || m.second_mmapper_backing_size()!=obj.size ||
           obj.alignment!=size || obj.flags!=0x400 || p.gpr[3]!=mmapper_address_reservation_->base ||
           p.gpr[5]!=0x40000 || (out&3) || out<m.main_stack_begin() || out>Memory::stack_end-4 ||
           !m.valid_output(out,4))return Stop::model_limit;
        const auto mapped=m.map_second_mmapper_object(mmapper_address_reservation_->base,mmapper_address_reservation_->size);
        if(!mapped)return Stop::model_limit;
        m.write(out,4,*mapped);p.gpr[3]=0;return Stop::running;
    }
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !m.sparse_initial_tls_active() || !mmapper_address_reservation_ || !mmapper_memory_object_ ||
       mmapper_address_reservation_->base!=base || mmapper_address_reservation_->size!=0x10000000 ||
       mmapper_memory_object_->id!=0x08000001 || mmapper_memory_object_->size!=size ||
       mmapper_memory_object_->alignment!=size || mmapper_memory_object_->flags!=0x400 ||
       p.gpr[3]!=base || p.gpr[4]!=mmapper_memory_object_->id || p.gpr[5]!=0x40000 ||
       (out&3) || out<m.main_stack_begin() || out>Memory::stack_end-4 || !m.valid_output(out,4))
        return Stop::model_limit;
    if(!m.map_mmapper_object(base))return Stop::model_limit;
    m.write(out,4,base);p.gpr[3]=0; // CELL_OK
    return Stop::running;
}
Stop Lv2Process::mmapper_allocate_memory(Ppu& p,Memory& m) noexcept {
    if(mmapper_teardown_started_)return Stop::model_limit;
    // SDK: s32 sysMMapperAllocateMemory(size_t,u64,sys_mem_id_t*).
    // Only the observed 1MiB-page request and aligned stack output
    // in the actual single-CPU sparse startup profile are admitted.
    constexpr std::uint32_t size=Memory::mmapper_object_bytes,id=0x08000001u;
    const auto out=p.gpr[5];
    if(extended_mmapper_allocation_enabled_ && mmapper_memory_object_){
        // General size/alignment within a bounded private two-object model.
        // No VA mapping is implied by allocating a physical object.
        if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
           p.gpr[13]!=Memory::initial_tls_tp || !m.sparse_initial_tls_active() ||
           !mmapper_address_reservation_ || !m.extended_mmapper_quota_enabled() || !m.mmapper_mapped() ||
           second_mmapper_object_ || m.second_mmapper_backing_size() ||
           p.gpr[4]!=0x400 || (out&3) || out<m.main_stack_begin() || out>Memory::stack_end-4 ||
           !m.valid_output(out,4) || p.gpr[3]>UINT32_MAX)
            return Stop::model_limit;
        const auto requested=static_cast<std::uint32_t>(p.gpr[3]);
        if(!requested || requested%size){p.gpr[3]=signed_result(0x80010010u);return Stop::running;}
        if(!m.allocate_second_mmapper_object(requested)){p.gpr[3]=signed_result(no_mem);return Stop::running;}
        constexpr std::uint32_t second_id=0x08000002u;
        second_mmapper_object_=MmapperMemoryObject{second_id,requested,size,0x400};
        m.write(out,4,second_id);p.gpr[3]=0;return Stop::running;
    }
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !m.sparse_initial_tls_active() || !mmapper_address_reservation_ || mmapper_memory_object_ ||
       p.gpr[3]!=size || p.gpr[4]!=0x400 || (out&3) ||
       out<m.main_stack_begin() || out>Memory::stack_end-4 || !m.valid_output(out,4))
        return Stop::model_limit;
    // The chosen opaque handle is local to this bounded model, not an
    // address. Allocate private backing and charge shared physical quota.
    if(!m.allocate_mmapper_object(size))return Stop::model_limit;
    m.write(out,4,id);
    mmapper_memory_object_=MmapperMemoryObject{id,size,size,0x400};
    p.gpr[3]=0; // signed status CELL_OK
    return Stop::running;
}
Stop Lv2Process::mmapper_reserve_address(Ppu& p,Memory& m) noexcept {
    if(mmapper_teardown_started_)return Stop::model_limit;
    // Primary PSL1GHT raw330 signature: size, flags, alignment, u32*.
    // The pinned sample reserves VA space before allocating physical pages.
    // Only its exact 256MiB/0x40f/default-alignment request is modeled.
    constexpr std::uint32_t base=Memory::sparse_image_end, size=0x10000000;
    static_assert(base==0x20000000u && base+size==0x30000000u);
    const auto out=p.gpr[6];
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ ||
       mmapper_address_reservation_ || !m.has_sparse_image() ||
       m.size()>Memory::sparse_image_begin || p.gpr[3]!=size ||
       p.gpr[4]!=0x40f || p.gpr[5] || (out&3) ||
       !m.writable_sparse_range(out,4) || !m.valid_output(out,4))
        return Stop::model_limit;
    // The fixed chosen interval is disjoint from all existing static,
    // stack and RSX ranges; the existing heap starts exactly at its end.
    // Assert absence at each 64KiB page before reservation. Neither this
    // operation nor the stored metadata grants access to the hole.
    for(std::uint64_t a=base;a<base+size;a+=0x10000u)
        if(m.covers(a,1) || m.data_prefix(a,1,false) || m.data_prefix(a,1,true))
            return Stop::model_limit;
    m.write(out,4,base);
    mmapper_address_reservation_=MmapperAddressReservation{base,size,0x40f};
    p.gpr[3]=0; // signed status CELL_OK
    return Stop::running;
}
bool Lv2Process::joined_spu_mapping_quiescent(const Memory& m) const noexcept {
    if(!joined_spu_mapping_teardown_reference_enabled_ || !spu_group_reference_ || spu_image_reference_ ||
       !m.spu_image_backing().empty() || !valid_spu_user_event_connections())return false;
    const auto& g=*spu_group_reference_;
    if(!g.started||!g.completed||!g.joined||!g.closed_image_id||g.initialized_threads!=g.count||g.exited_threads!=g.count||
       m.spu_group_context_backing().size()!=g.context_bytes)return false;
    constexpr auto base=Memory::mmapper_map_base,size=Memory::mmapper_object_bytes;
    const auto historically_mapped=[](std::uint64_t ea,unsigned n){return ea>=base&&ea-base<=size&&n<=size-(ea-base);};
    std::uint32_t finished=0;
    for(std::size_t i=0;i<spu_thread_references_.size();++i){
        const auto& t=spu_thread_references_[i];const auto& a=running_spu_references_[i];
        if(!t&&!a)continue;
        if(!t||!a||t->context||t->option||t->slot!=i||i>=g.count||t->group_id!=g.id||t->image_id!=g.closed_image_id||
           !t->mapped_id_output||*t->mapped_id_output!=t->arguments[0]||
           !a->context||!a->thread_exit_status||!a->stop||a->stop->reason!=Stop::signal||a->stop->detail!=0x102||
           a->signal_wait||a->mailbox_wait||a->decrementer_wait||!a->signal_channels||
           !a->signal_channels->owned_mapped_sync_retired_quiescent(m,*a->context,t->arguments[0]))return false;
        const auto& spans=a->signal_channels->owned_mapped_read_spans();
        for(const auto& span:spans)if(!span||!historically_mapped(span->ea,span->bytes)||
            span->lsa>Spu::local_size||span->bytes>Spu::local_size-span->lsa)return false;
        ++finished;
    }
    return finished==g.count;
}
Stop Lv2Process::mmapper_unmap_memory(Ppu& p,Memory& m) noexcept {
    // PSL1GHT sysMMapperUnmapMemory(start_addr, sys_mem_id_t*). The
    // exact owned process mapping is detached, not the physical backing.
    constexpr auto base=Memory::mmapper_map_base,size=Memory::mmapper_object_bytes;
    const auto out=p.gpr[4];
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !m.sparse_initial_tls_active() ||
       p.gpr[13]!=Memory::initial_tls_tp || spu_image_reference_ ||
       (spu_group_reference_ && !joined_spu_mapping_quiescent(m)) ||
       rsx_context_ || second_mmapper_object_ || m.second_mmapper_backing_size() || m.second_mmapper_map_base() ||
       !mmapper_address_reservation_ || mmapper_address_reservation_->base!=base ||
       mmapper_address_reservation_->size!=0x10000000 || (out&3) || out<m.main_stack_begin() || out>Memory::stack_end-4 || !m.valid_output(out,4))
        return Stop::model_limit;
    // The pinned SDK sbrk sentinel has base zero and no allocation. Its
    // real unmap fails EINVAL, preserving the caller's prior output word.
    if(mmapper_teardown_started_ && !m.mmapper_mapped() && (p.gpr[3]==0 || p.gpr[3]==base)){
        p.gpr[3]=signed_result(invalid);return Stop::running;
    }
    if(mmapper_teardown_started_ || !mmapper_memory_object_ || mmapper_memory_object_->id!=0x08000001 || mmapper_memory_object_->size!=size ||
       mmapper_memory_object_->alignment!=size || mmapper_memory_object_->flags!=0x400 ||
       p.gpr[3]!=base)
        return Stop::model_limit;
    // Refuse rather than orphan any registered users of the mapping. The
    // shutdown profile allows no remap/handle recycling after teardown.
    for(const auto& q:lwmutex_queues())if(q.control>=base && q.control<base+size)return Stop::model_limit;
    for(std::size_t i=0;i<sparse_spinlock_count_;++i)
        if(sparse_spinlocks_[i].address>=base && sparse_spinlocks_[i].address<base+size)return Stop::model_limit;
    if(!m.unmap_single_mmapper_object(base))return Stop::model_limit;
    mmapper_teardown_started_=true;
    m.write(out,4,mmapper_memory_object_->id);p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::mmapper_free_memory(Ppu& p,Memory& m) noexcept {
    // PSL1GHT sysMMapperFreeMemory(sys_mem_id_t). Only the exact previously
    // detached owned handle can relinquish its physical quota.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || p.gpr[13]!=Memory::initial_tls_tp ||
       !mmapper_teardown_started_ || !mmapper_address_reservation_ || second_mmapper_object_)return Stop::model_limit;
    if(!mmapper_memory_object_ && !m.mmapper_backing_size() && p.gpr[3]==0x08000001){
        p.gpr[3]=signed_result(0x80010005u);return Stop::running; // retired ID: ESRCH
    }
    if(!mmapper_memory_object_ || p.gpr[3]!=mmapper_memory_object_->id || mmapper_memory_object_->id!=0x08000001 ||
       mmapper_memory_object_->size!=Memory::mmapper_object_bytes || second_mmapper_object_ ||
       m.mmapper_mapped() || !m.free_unmapped_single_mmapper_object())return Stop::model_limit;
    mmapper_memory_object_.reset();p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::mmapper_free_address(Ppu& p,Memory& m) noexcept {
    // PSL1GHT raw331. Release only the exact empty owned reservation;
    // no physical backing or quota change is implied by VA release.
    constexpr auto base=Memory::mmapper_map_base;
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || p.gpr[13]!=Memory::initial_tls_tp ||
       !mmapper_teardown_started_ || p.gpr[3]!=base || mmapper_memory_object_ || second_mmapper_object_ ||
       m.mmapper_mapped() || m.mmapper_backing_size() || m.second_mmapper_map_base() || m.second_mmapper_backing_size())
        return Stop::model_limit;
    if(!mmapper_address_reservation_){p.gpr[3]=signed_result(invalid);return Stop::running;}
    if(mmapper_address_reservation_->base!=base || mmapper_address_reservation_->size!=0x10000000)return Stop::model_limit;
    for(std::uint64_t a=base;a<base+0x10000000ull;a+=0x10000u)
        if(m.covers(a,1) || m.data_prefix(a,1,false) || m.data_prefix(a,1,true))return Stop::model_limit;
    mmapper_address_reservation_.reset();p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::sparse_spinlock_initialize(Ppu& p,Memory& m) noexcept {
    // Primary PSL1GHT ABI: void sysSpinlockInitialize(s32*).
    // Only the explicit pre-start high-RW single-PPU profile is modeled.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || sparse_spinlock_initializations_>=64)
        return Stop::model_limit;
    const auto address=p.gpr[3];
    if((address&3) || !m.writable_sparse_range(address,4) || !m.valid_output(address,4))
        return Stop::model_limit;
    if(sparse_spinlock_lock_enabled_){
        // Record only this explicit lock profile's successful init words.
        // Reinitializing a live owned lock is not modeled as an unlock.
        std::size_t i=0;
        for(;i<sparse_spinlock_count_;++i)if(sparse_spinlocks_[i].address==address)break;
        if(i==sparse_spinlock_count_ && i==sparse_spinlocks_.size())return Stop::model_limit;
        if(i<sparse_spinlock_count_ && sparse_spinlocks_[i].held)return Stop::model_limit;
        m.write(address,4,0);
        if(i==sparse_spinlock_count_)sparse_spinlocks_[sparse_spinlock_count_++]={address,false};
    }else m.write(address,4,0);
    ++sparse_spinlock_initializations_;
    return Stop::running; // void: no synthesized r3 return status
}
Stop Lv2Process::sparse_spinlock_lock(Ppu& p,Memory& m) noexcept {
    // Primary SDK declaration is void sysSpinlockLock(s32*).
    // Reference HLE models the acquired word as 0xabadcafe; accept
    // only a zero-valued word initialized in this explicit profile.
    // No thread competition or wait, and an owned record cannot be
    // unlocked by a guest raw write that happens to replace the marker.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || sparse_spinlock_locks_>=64)
        return Stop::model_limit;
    const auto address=p.gpr[3];
    if((address&3) || !m.writable_sparse_range(address,4) || !m.valid_output(address,4))
        return Stop::model_limit;
    std::size_t i=0;
    for(;i<sparse_spinlock_count_;++i)if(sparse_spinlocks_[i].address==address)break;
    if(i==sparse_spinlock_count_ || sparse_spinlocks_[i].held || m.read(address,4)!=0)
        return Stop::model_limit;
    m.write(address,4,0xabadcafeu);
    sparse_spinlocks_[i].held=true;
    ++sparse_spinlock_locks_;
    return Stop::running; // void: no synthesized return status
}
Stop Lv2Process::sparse_spinlock_unlock(Ppu& p,Memory& m) noexcept {
    // Primary SDK declaration: void sysSpinlockUnlock(s32*).
    // Only the explicit prior owner of a known initialized, held
    // high sparse word with the exact reference-model marker can
    // release it. An arbitrary marker or forged raw write is not
    // an ownership grant or release operation.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || sparse_spinlock_unlocks_>=64)
        return Stop::model_limit;
    const auto address=p.gpr[3];
    if((address&3) || !m.writable_sparse_range(address,4) || !m.valid_output(address,4))
        return Stop::model_limit;
    std::size_t i=0;
    for(;i<sparse_spinlock_count_;++i)if(sparse_spinlocks_[i].address==address)break;
    if(i==sparse_spinlock_count_ || !sparse_spinlocks_[i].held || m.read(address,4)!=0xabadcafeu)
        return Stop::model_limit;
    m.write(address,4,0);
    sparse_spinlocks_[i].held=false;
    ++sparse_spinlock_unlocks_;
    return Stop::running; // void: no synthesized return status
}
Stop Lv2Process::create_lwmutex(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p && !(thread_pair_ && thread_pair_->sync_services && thread_pair_->admitted_child(p) && main_memory_==&m))
        return Stop::model_limit;
    const auto target=p.gpr[3], attr=p.gpr[4];
    // All checks precede resource creation and guest writes. Require a whole,
    // aligned 24-byte control object, including its untouched padding word.
    // Only the observed mapped startup control block and immutable
    // attribute record get this explicit exception. HLE byte-buffer and
    // regular output permissions remain unchanged for the whole mapping.
    const bool mapped_control=mapped_lwmutex_create_enabled_ && main_cpu_==&p &&
        main_memory_==&m && !thread_pair_ && tls_ready_ && mmapper_memory_object_ &&
        m.mmapper_mapped() && target==Memory::mmapper_map_base+0xe0 && m.covers(target,24) &&
        attr==0x10000300 && m.data_prefix(attr,16,false)==16 && !m.data_prefix(attr,16,true);
    constexpr auto initial_tls_first_control=Memory::initial_tls_data+0x5d8;
    constexpr auto initial_tls_second_control=Memory::initial_tls_data+0x698;
    constexpr auto initial_tls_third_control=Memory::initial_tls_data+0x758;
    // The second observed control has a separate pre-start gate; reusing the
    // first profile must still stop here. Require prior owned queue creation,
    // not merely copied TLS bytes or a guest-supplied queue identifier.
    const auto queues=lwmutex_queues();
    const auto owned_queue=[&](auto control){
        return std::any_of(queues.begin(),queues.end(),[&](const auto& q){
            return q.control==control && q.attribute==0x12 && !q.name_be;});
    };
    const bool second_control=tls_second_lwmutex_create_enabled_ &&
        target==initial_tls_second_control && owned_queue(initial_tls_first_control);
    // Third and final observed control remains separately opt-in, with both
    // earlier real queue records required. No offset interval is admitted.
    const bool third_control=tls_third_lwmutex_create_enabled_ &&
        target==initial_tls_third_control && owned_queue(initial_tls_first_control) &&
        owned_queue(initial_tls_second_control);
    // A genuinely owned immutable source record is not identified by a
    // particular application's absolute address. Preserve legacy default
    // while opting in to readable, aligned, backed sparse RO attributes.
    const bool alternate_tls_attr=tls_ro_lwmutex_attributes_enabled_ && m.has_sparse_image() &&
        attr>=Memory::sparse_image_begin && attr<=Memory::sparse_image_end-16 &&
        !(attr&3) && m.data_prefix(attr,16,false)==16 && !m.data_prefix(attr,16,true);
    const bool tls_control=tls_lwmutex_create_enabled_ && main_cpu_==&p && main_memory_==&m &&
        !thread_pair_ && tls_ready_ && p.gpr[13]==Memory::initial_tls_tp &&
        (target==initial_tls_first_control || second_control || third_control) && m.owned_initial_tls_range(target,24) && m.covers(target,24) &&
        ((attr==0x10000300 && m.data_prefix(attr,16,false)==16 && !m.data_prefix(attr,16,true)) || alternate_tls_attr);
    const bool owned_control=mapped_control||tls_control;
    if ((target&7) || (attr&3) || (!owned_control && m.data_prefix(target,24,true)!=24) ||
        m.data_prefix(attr,16,false)!=16) return Stop::memory;
    if(owned_control && (m.read(target,8) || m.read(target+8,8) || m.read(target+16,4) ||
       m.read(attr,4)!=2 || m.read(attr+4,4)!=0x10 || m.read(attr+8,8)!=0))return Stop::model_limit;
    const auto policy=static_cast<std::uint32_t>(m.read(attr,4));
    const auto recursion=static_cast<std::uint32_t>(m.read(attr+4,4));
    if ((recursion!=0x10 && recursion!=0x20) || !policy || policy>4) {
        p.gpr[3]=signed_result(invalid);
        return Stop::running;
    }
    // Only the common FIFO and priority policies are verified in this profile.
    if (policy!=1 && policy!=2) return Stop::model_limit;
    if (mutex_count_==lwmutex_limit || mutex_generation_==0xffffff) return Stop::model_limit;
    for (const auto& live : lwmutex_queues())
        if (target<std::uint64_t{live.control}+24 && live.control<target+24)
            return Stop::model_limit;  // never silently replace a live guest resource
    for(const auto& live:lwcond_queues())
        if(target<std::uint64_t{live.control}+8u && live.control<target+24u)return Stop::model_limit;
    const auto name=m.read(attr+8,8); // snapshot prior to writes; may alias target
    const auto id=0x95000000u+(++mutex_generation_);
    const auto flags=policy|recursion;
    m.write(target,8,0xffffffff00000000ull);  // owner free, no waiters
    m.write(target+8,4,flags);
    m.write(target+12,4,0); // recursive depth
    m.write(target+16,4,id);
    mutexes_[mutex_count_++]={static_cast<std::uint32_t>(target),id,flags,name};
    p.gpr[3]=0;
    return Stop::running;
}

Stop Lv2Process::change_lwmutex(Ppu& p,Memory& m,PrxKind operation) noexcept {
    const auto obj=p.gpr[3];
    const bool mapped_control=main_cpu_==&p && main_memory_==&m && !thread_pair_ && tls_ready_ && mmapper_memory_object_ &&
        m.mmapper_mapped() && obj==Memory::mmapper_map_base+0xe0 && m.covers(obj,24);
    const bool mapped_lock=mapped_control && mapped_lwmutex_lock_enabled_ && operation==PrxKind::lwmutex_lock;
    const bool mapped_recursive_unlock=mapped_control && mapped_lwmutex_recursive_unlock_enabled_ && operation==PrxKind::lwmutex_unlock;
    constexpr auto initial_tls_first_control=Memory::initial_tls_data+0x5d8;
    constexpr auto initial_tls_second_control=Memory::initial_tls_data+0x698;
    constexpr auto initial_tls_third_control=Memory::initial_tls_data+0x758;
    const bool owned_tls_control=main_cpu_==&p && main_memory_==&m && !thread_pair_ && tls_ready_ && p.gpr[13]==Memory::initial_tls_tp &&
        m.owned_initial_tls_range(obj,24) && m.covers(obj,24);
    const bool tls_second_lock=tls_second_lwmutex_lock_enabled_ && operation==PrxKind::lwmutex_lock &&
        obj==initial_tls_second_control && owned_tls_control;
    const bool tls_owned_operation=tls_owned_lwmutex_operations_enabled_ &&
        (operation==PrxKind::lwmutex_lock || operation==PrxKind::lwmutex_unlock) && owned_tls_control &&
        (obj==initial_tls_first_control || obj==initial_tls_second_control || obj==initial_tls_third_control);
    if ((obj&7) || (!mapped_lock && !mapped_recursive_unlock && !tls_second_lock && !tls_owned_operation &&
        (m.data_prefix(obj,24,false)!=24 || m.data_prefix(obj,24,true)!=24)))
        return Stop::memory;
    if (main_cpu_!=&p) return Stop::model_limit;
    const auto queues=lwmutex_queues();
    const auto q=std::find_if(queues.begin(),queues.end(),[&](const auto& v){return v.control==obj;});
    constexpr std::uint32_t dead_owner=0xfffffffeu;
    if(mapped_lock || mapped_recursive_unlock){
        // Unlock has only a control pointer argument; do not treat r4 as a timeout.
        if((mapped_lock && p.gpr[4]) || q==queues.end() || q->attribute!=0x12 || q->name_be)return Stop::model_limit;
        const bool free=m.read(obj,8)==0xffffffff00000000ull && !m.read(obj+12,4);
        const auto owned_tls_queue=[&](auto offset){
            const auto control=Memory::initial_tls_data+offset;
            return m.owned_initial_tls_range(control,24) && std::any_of(queues.begin(),queues.end(),[&](const auto& entry){
                return entry.control==control && entry.attribute==0x12 && !entry.name_be;});
        };
        // Separately opt in only to the same sole owner, observed priority/recursive
        // control, no waiters, and existing three owned startup TLS resources.
        // The ordinary handler below validates the queue identity and handles
        // increment or saturation without replacing ownership or other words.
        const bool reacquire=mapped_lwmutex_recursive_lock_enabled_ && p.gpr[13]==Memory::initial_tls_tp &&
            m.read(obj,4)==main_thread_id && !m.read(obj+4,4) &&
            owned_tls_queue(0x5d8) && owned_tls_queue(0x698) && owned_tls_queue(0x758);
        // Counted release and final release are distinct opt-ins. The latter
        // only permits the same validated sole owner at depth zero with no
        // waiters; the ordinary handler below changes the owner to free.
        if(mapped_recursive_unlock){
            if(!reacquire || (!m.read(obj+12,4) && !mapped_lwmutex_final_unlock_enabled_))return Stop::model_limit;
        }
        else if(!free && !reacquire)return Stop::model_limit;
    }
    // Exact three created initial TLS controls, each with its own real queue,
    // owned span and matching control fields. Under the new opt-in only, the
    // normal single-owner handler may lock or unlock a valid recursive control.
    if(tls_second_lock || tls_owned_operation){
        if((operation==PrxKind::lwmutex_lock && p.gpr[4]) || q==queues.end() || q->attribute!=0x12 || q->name_be)return Stop::model_limit;
        const bool free=m.read(obj,8)==0xffffffff00000000ull && !m.read(obj+12,4);
        const bool same_owner=tls_owned_operation && m.read(obj,4)==main_thread_id && !m.read(obj+4,4);
        if(operation==PrxKind::lwmutex_unlock){if(!same_owner)return Stop::model_limit;}
        else if(!free && !same_owner)return Stop::model_limit;
    }
    if (q==queues.end()) {
        // The dead marker reports an error without looking up/releasing any ID.
        // Never let copied bytes create an object, or let an old queue ID target
        // a different live resource.
        if (m.read(obj,4)!=dead_owner) return Stop::model_limit;
        p.gpr[3]=signed_result(operation==PrxKind::lwmutex_unlock?0x80010009u:invalid);
        return Stop::running;
    }
    if (m.read(obj+16,4)!=q->id || m.read(obj+8,4)!=q->attribute)
        return Stop::model_limit;  // never infer an object from a guest-supplied ID
    const auto owner=m.read(obj,4),waiters=m.read(obj+4,4),depth=m.read(obj+12,4);
    constexpr std::uint32_t free_owner=UINT32_MAX;
    const bool recursive=(q->attribute&0x10)!=0;
    // Guest words are authoritative, including compatible inlined accesses. No
    // other thread, slow-path wait, half-initialized or reserved state is modeled.
    if (waiters || (owner!=free_owner && owner!=main_thread_id) ||
        (depth && (owner==free_owner || !recursive))) return Stop::model_limit;
    std::uint32_t rc=0;
    if (operation==PrxKind::lwmutex_destroy) {
        // Never retire a mutex still referenced by an owned condition.
        for(const auto& cond:lwcond_queues())if(cond.mutex_control==q->control && cond.mutex_id==q->id)return Stop::model_limit;
        if (owner==main_thread_id) rc=0x8001000a; // EBUSY, including recursive ownership
        else {
            // Single-main-thread model, queue and complete writable object validated.
            // Simultaneous waiters/foreign owners do not get simulated unlocks.
            const auto idx=static_cast<std::size_t>(q-queues.begin());
            m.write(obj,4,dead_owner);
            mutexes_[idx]=mutexes_[--mutex_count_]; // forget only the matched queue
            mutexes_[mutex_count_]={};
        }
    } else if (operation==PrxKind::lwmutex_lock) {
        // r4 timeout is microseconds, zero means unbounded. With no contention
        // all supported calls decide immediately, regardless of timeout.
        if (owner==free_owner) m.write(obj,4,main_thread_id);
        else if (!recursive) rc=0x80010008; // EDEADLK
        else if (depth==UINT32_MAX) rc=0x80010011; // EKRESOURCE
        else m.write(obj+12,4,depth+1);
    } else {
        if (owner!=main_thread_id) rc=0x80010009; // EPERM
        else if (depth) m.write(obj+12,4,depth-1);
        else m.write(obj,4,free_owner);
    }
    p.gpr[3]=signed_result(rc);
    return Stop::running;
}

bool Lv2Process::stable_lwcond_control(const Memory& m,std::uint64_t a,std::uint64_t n) const noexcept {
    // No heap, transient mapping, device, worker stack or TLS ownership is inferred.
    const bool stable_image=a<Memory::sparse_image_end && n<=Memory::sparse_image_end-a;
    const bool stable_stack=a>=m.main_stack_begin() && a<Memory::stack_end && n<=Memory::stack_end-a;
    return (stable_image || stable_stack) && m.data_prefix(a,n,false)==n && m.data_prefix(a,n,true)==n;
}
bool Lv2Process::validate_lwcond_mutex(const Memory& m,const LwMutexQueue& q) const noexcept {
    const auto a=q.control;
    if((a&7u) || !stable_lwcond_control(m,a,24) || m.read(a+8,4)!=q.attribute || m.read(a+16,4)!=q.id || m.read(a+4,4))return false;
    const auto owner=m.read(a,4),depth=m.read(a+12,4);
    return (owner==UINT32_MAX && !depth) || (owner==main_thread_id && (!depth || (q.attribute&0x10u)));
}
Stop Lv2Process::lwcond_reference_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || pending_lwcond_wait_ || rsx_context_ ||
       (spu_group_reference_ && spu_group_reference_->started))return Stop::model_limit;
    const auto target=p.gpr[3];
    if((target&3u) || !stable_lwcond_control(m,target,8))return Stop::memory;
    const auto controls=lwcond_queues();
    const auto queues=lwmutex_queues();
    const auto found=std::find_if(controls.begin(),controls.end(),[&](const auto& c){return c.control==target;});
    if(nid==0xda0eb71a){
        const auto mutex=p.gpr[4],attr=p.gpr[5];
        if((mutex&7u) || !stable_lwcond_control(m,mutex,24) || m.data_prefix(attr,8,false)!=8)return Stop::memory;
        const auto q=std::find_if(queues.begin(),queues.end(),[&](const auto& x){return x.control==mutex;});
        if(q==queues.end() || !validate_lwcond_mutex(m,*q) || lwcond_count_==lwconds_.size() || lwcond_generation_==0xffffffu)return Stop::model_limit;
        for(const auto& c:controls)if(target<std::uint64_t{c.control}+8u && c.control<target+8u)return Stop::model_limit;
        for(const auto& l:queues)if(target<std::uint64_t{l.control}+24u && l.control<target+8u)return Stop::model_limit;
        const auto name=m.read(attr,8); // snapshot an opaque binary name before any overlapping output
        const auto id=0x97000000u+(++lwcond_generation_);
        m.write(target,4,mutex);m.write(target+4,4,id);
        lwconds_[lwcond_count_++]={static_cast<std::uint32_t>(target),id,q->control,q->id,name};
        p.gpr[3]=0;return Stop::running;
    }
    if(found==controls.end() || m.read(target,4)!=found->mutex_control || m.read(target+4,4)!=found->id)return Stop::model_limit;
    const auto q=std::find_if(queues.begin(),queues.end(),[&](const auto& x){return x.control==found->mutex_control && x.id==found->mutex_id;});
    if(q==queues.end() || !validate_lwcond_mutex(m,*q))return Stop::model_limit;
    if(nid==0x1c9a942c){
        // This profile has no queued waiters when a guest instruction can run.
        m.write(target+4,4,0xfffffffeu); // retired queue marker, associated pointer preserved
        const auto idx=static_cast<std::size_t>(found-controls.begin());
        lwconds_[idx]=lwconds_[--lwcond_count_];lwconds_[lwcond_count_]={};
        p.gpr[3]=0;return Stop::running;
    }
    if(nid==0xef87a695 || nid==0xe9a1bd84){
        // Empty condition queue: signal is not latched and creates no wake.
        p.gpr[3]=0;return Stop::running;
    }
    if(nid!=0x2a6d9d51)return Stop::unhandled_import;
    if(m.read(q->control,4)!=main_thread_id){p.gpr[3]=signed_result(0x80010009u);return Stop::running;}
    const auto timeout=p.gpr[4];
    if(!timeout || timeout>event_timeout_limit_us || timeout>UINT64_MAX-clock_us_)return Stop::model_limit;
    pending_lwcond_wait_=PendingLwCondWait{found->control,found->id,q->control,q->id,q->attribute,
        static_cast<std::uint32_t>(m.read(q->control+12,4)),p.pc,timeout};
    // Atomically drop sole ownership and recursive depth before suspension.
    m.write(q->control,4,UINT32_MAX);m.write(q->control+12,4,0);
    wake_us_=clock_us_+timeout;
    return Stop::timer_wait;
}
bool Lv2Process::complete_lwcond_wait(Ppu& p,Memory& m) noexcept {
    if(!pending_lwcond_wait_)return false;
    const auto w=*pending_lwcond_wait_;
    const auto controls=lwcond_queues();const auto queues=lwmutex_queues();
    const auto c=std::find_if(controls.begin(),controls.end(),[&](const auto& v){return v.control==w.control && v.id==w.id && v.mutex_control==w.mutex_control && v.mutex_id==w.mutex_id;});
    const auto q=std::find_if(queues.begin(),queues.end(),[&](const auto& v){return v.control==w.mutex_control && v.id==w.mutex_id && v.attribute==w.attribute;});
    if(main_cpu_!=&p || main_memory_!=&m || p.pc!=w.pc || p.gpr[3]!=w.control || p.gpr[4]!=w.timeout ||
       c==controls.end() || q==queues.end() || !stable_lwcond_control(m,w.control,8) ||
       m.read(w.control,4)!=w.mutex_control || m.read(w.control+4,4)!=w.id || !validate_lwcond_mutex(m,*q) ||
       m.read(w.mutex_control,4)!=UINT32_MAX || m.read(w.mutex_control+12,4))return false;
    m.write(w.mutex_control,4,main_thread_id);m.write(w.mutex_control+12,4,w.depth);
    p.gpr[3]=signed_result(0x8001000bu); // CELL_ETIMEDOUT, never a successful signal
    pending_lwcond_wait_.reset();return true;
}

namespace {
constexpr std::uint64_t control=Memory::rsx_context_base;
constexpr std::uint64_t driver=control+Memory::rsx_device_bytes;
constexpr std::uint64_t reports=driver+Memory::rsx_device_bytes;
constexpr std::uint64_t put=control+0x40,get=control+0x44,ref=control+0x48;
constexpr std::uint64_t handlers=driver+0x12c0,handler_queue=driver+0x12d0;
}
// Only one authentic static1 capture boundary. This validator reads the
// actual mapped FIFO and local source ranges, stages all observation data,
// and does not change any GPU state, guest data, GET, REF, or publish count.
// The caller's independently supplied shader and vertex bytes remain the
// source oracle. Scalar register values are the pinned observed profile.
void Lv2Process::inspect_static1_live_fifo(const Memory& m,std::uint32_t published,
                                           std::uint32_t consumed,std::uint32_t reference) noexcept {
    Static1LiveFifoObservation observed;
    observed.guest_put=published;observed.guest_get=consumed;observed.guest_ref=reference;
    auto reject=[&](Static1CaptureFailure failure,std::uint32_t io,std::uint32_t method,std::uint32_t value){
        // No partially validated capture/state escapes a failed inspection.
        Static1LiveFifoObservation failed;
        failed.failure=failure;failed.guest_put=published;failed.guest_get=consumed;failed.guest_ref=reference;
        failed.reject_io=io;failed.reject_method=method;failed.reject_value=value;
        static1_live_fifo_observation_=failed;
    };
    if(!static1_capture_expected_ || consumed!=0x1000u || published!=0x127cu || reference!=UINT32_MAX ||
       !gcm_first_segment_ || !rsx_context_ || rsx_fifo_stats_.publishes ||
       gcm_first_segment_->io!=0x30100000u || m.read(gcm_first_segment_->context+8,4)!=0x3010127cu){
        reject(Static1CaptureFailure::boundary,consumed,0,published);return;
    }
    const auto& g=*gcm_first_segment_;
    const auto begin_ea=static_cast<std::uint64_t>(g.io)+consumed;
    const auto byte_count=published-consumed;
    const auto first_offset=m.rsx_io_offset(begin_ea),last_offset=m.rsx_io_offset(begin_ea+byte_count-1);
    if(!first_offset || !last_offset || *first_offset!=consumed || *last_offset!=published-1 ||
       m.data_prefix(begin_ea,byte_count,false)!=byte_count){
        reject(Static1CaptureFailure::boundary,consumed,0,0);return;
    }
    constexpr std::uint32_t width=1280,height=720,pitch=5120;
    constexpr std::uint64_t span=std::uint64_t(width)*height*4;
    constexpr GcmTileDescriptor color_tile{0,0,0,0,0,0x780000,0x1400};
    constexpr GcmTileDescriptor depth_tile{0,9,3,0,0x780000,0x3c0000,0x1400};
    auto display_matches=[&](unsigned id,std::uint32_t offset){
        if(!display_setup_ || !display_setup_->buffers[id])return false;
        const auto& d=*display_setup_->buffers[id];
        return d.offset==offset && d.pitch==pitch && d.width==width && d.height==height;
    };
    auto local_backed=[&](std::uint32_t offset,std::uint64_t size){
        return offset<m.rsx_local_size() && size<=m.rsx_local_size()-offset &&
            m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+offset,size,false)==size;
    };
    if(!gcm_depth_tile_metadata_enabled_ || rsx_raster_state_ ||
       !gcm_flip_handler_ || !gcm_flip_handler_->handler || !gcm_tile_info_ ||
       gcm_tile_info_->requests!=2 || gcm_tile_info_->bind_requests!=2 ||
       !gcm_tile_info_->bound[0] || !gcm_tile_info_->bound[1] ||
       gcm_tile_info_->slots[0]!=color_tile || gcm_tile_info_->slots[1]!=depth_tile ||
       !display_matches(0,0) || !display_matches(1,0x3c0000) ||
       !flip_append_ || flip_append_->commands ||
       !local_backed(0,span) || !local_backed(0x3c0000u,span) || !local_backed(0x780000u,span) ||
       std::uint64_t(0x3c0000)+span>color_tile.size ||
       std::uint64_t(0x780000)+span>std::uint64_t(depth_tile.offset)+depth_tile.size){
        reject(Static1CaptureFailure::metadata,consumed,0x194u,0);return;
    }
    for(unsigned i=2;i<gcm_tile_info_->slots.size();++i)
        if(gcm_tile_info_->bound[i] || gcm_tile_info_->slots[i]){
            reject(Static1CaptureFailure::metadata,consumed,0x194u,i);return;
        }
    for(unsigned i=2;i<display_setup_->buffers.size();++i)
        if(display_setup_->buffers[i]){
            reject(Static1CaptureFailure::metadata,consumed,0x194u,i);return;
        }
    struct Packet {std::uint32_t io,method,count;bool noninc;std::array<std::uint32_t,24> values;};
    constexpr std::array<Packet,45> packets{{
        {0x1000u,0x194u,1u,false,{0xfeed0000u}},
        {0x1008u,0x18cu,1u,false,{0xfeed0000u}},
        {0x1010u,0x1b4u,2u,false,{0xfeed0000u,0xfeed0000u}},
        {0x101cu,0x198u,1u,false,{0xfeed0000u}},
        {0x1024u,0x208u,6u,false,{0x90a0148u,0x1400u,0x3c0000u,0x780000u,0x0u,0x40u}},
        {0x1040u,0x22cu,1u,false,{0x1400u}},
        {0x1048u,0x280u,4u,false,{0x40u,0x40u,0x0u,0x0u}},
        {0x105cu,0x220u,1u,false,{0x1u}},
        {0x1064u,0x2b8u,1u,false,{0x0u}},
        {0x106cu,0x200u,2u,false,{0x5000000u,0x2d00000u}},
        {0x1078u,0x1d88u,1u,false,{0x12d0u}},
        {0x1080u,0x324u,1u,false,{0x1010101u}},
        {0x1088u,0x370u,1u,false,{0x0u}},
        {0x1090u,0xa00u,2u,false,{0x5000000u,0x2d00000u}},
        {0x109cu,0x394u,2u,false,{0x0u,0x3f800000u}},
        {0x10a8u,0xa20u,8u,false,{0x44200000u,0x43b40000u,0x3f000000u,0x0u,0x44200000u,0xc3b40000u,0x3f000000u,0x0u}},
        {0x10ccu,0xa20u,8u,false,{0x44200000u,0x43b40000u,0x3f000000u,0x0u,0x44200000u,0xc3b40000u,0x3f000000u,0x0u}},
        {0x10f0u,0x8c0u,2u,false,{0x5000000u,0x2d00000u}},
        {0x10fcu,0x1d90u,1u,false,{0x20202020u}},
        {0x1104u,0x310u,1u,false,{0x0u}},
        {0x110cu,0xa74u,1u,false,{0x1u}},
        {0x1114u,0xa6cu,1u,false,{0x201u}},
        {0x111cu,0x1d8cu,1u,false,{0xffffff00u}},
        {0x1124u,0x1d94u,1u,false,{0xf1u}},
        {0x112cu,0x100u,1u,false,{0x0u}},
        {0x1134u,0x1efcu,17u,false,{0x100u,0x3f800000u,0x0u,0x0u,0x0u,0x0u,0x3f800000u,0x80000000u,0x0u,0x0u,0x0u,0xbf80068eu,0xc0000347u,0x0u,0x0u,0xbf800000u,0x0u}},
        {0x117cu,0x1e9cu,2u,false,{0x0u,0x0u}},
        {0x1188u,0xb80u,24u,false,{}},
        {0x11ecu,0x1ff0u,1u,false,{0x7u}},
        {0x11f4u,0x1ef8u,1u,false,{0x20ffffu}},
        {0x11fcu,0x8e4u,1u,false,{0xb43001u}},
        {0x1204u,0x1ff4u,1u,false,{0x4020u}},
        {0x120cu,0xb40u,1u,false,{0x1u}},
        {0x1214u,0x1d60u,1u,false,{0x2000440u}},
        {0x121cu,0x1740u,1u,false,{0x1832u}},
        {0x1224u,0x1680u,1u,false,{0xb40000u}},
        {0x122cu,0x1744u,1u,false,{0x1844u}},
        {0x1234u,0x1684u,1u,false,{0xb4000cu}},
        {0x123cu,0x1748u,1u,false,{0x1822u}},
        {0x1244u,0x1688u,1u,false,{0xb40010u}},
        {0x124cu,0x1714u,3u,true,{0x0u,0x0u,0x0u}},
        {0x125cu,0x1808u,1u,false,{0x5u}},
        {0x1264u,0x1814u,1u,false,{0x5000000u}},
        {0x126cu,0x1808u,1u,false,{0x0u}},
        {0x1274u,0x50u,1u,false,{0x1u}},

    }};
    std::uint32_t at=consumed;
    bool inside_scope=false,drawn=false;
    for(const auto& packet:packets){
        const auto h=m.read_rsx_io_word(at);
        const auto expected_header=(packet.count<<18)|packet.method|(packet.noninc?0x40000000u:0u);
        if(!h || at!=packet.io || *h!=expected_header ||
           packet.count>(published-at-4)/4){
            reject(Static1CaptureFailure::packet,at,h?(*h&0x1ffcu):0,h.value_or(0));return;
        }
        observed.fifo[(at-consumed)/4]=*h;
        for(std::uint32_t i=0;i<packet.count;++i){
            const auto arg=m.read_rsx_io_word(at+4+4*i);
            const auto expected=packet.method==0xb80u?static1_capture_expected_->vp_words[i]:packet.values[i];
            if(!arg || *arg!=expected){
                reject(packet.method==0xb80u?Static1CaptureFailure::source:Static1CaptureFailure::payload,
                       at+4+4*i,packet.method+(packet.noninc?0:4*i),arg.value_or(0));return;
            }
            observed.fifo[(at-consumed)/4+1+i]=*arg;
            if(packet.method==0xb80u)observed.source.vp_words[i]=*arg;
        }
        const auto first_arg=observed.fifo[(at-consumed)/4+1];
        // Derive the admitted draw-scope observation from the actual
        // BEGIN, DRAW_ARRAYS, END and reference packets, not from claims
        // about the number of draws that a renderer might execute.
        if(packet.method==0x1808u){
            if(first_arg!=0){
                if(inside_scope || observed.draw_scopes || drawn){
                    reject(Static1CaptureFailure::packet,at,packet.method,first_arg);return;
                }
                inside_scope=true;observed.draw_mode=first_arg;observed.begin_io=at;
            }else{
                if(!inside_scope || !drawn){
                    reject(Static1CaptureFailure::packet,at,packet.method,first_arg);return;
                }
                inside_scope=false;++observed.draw_scopes;observed.end_io=at+8u;
            }
        }else if(packet.method==0x1814u){
            if(!inside_scope || drawn){
                reject(Static1CaptureFailure::packet,at,packet.method,first_arg);return;
            }
            drawn=true;observed.draw_first=first_arg&0x00ffffffu;
            observed.draw_count=(first_arg>>24)+1u;
        }else if(packet.method==0x50u){
            if(inside_scope || !drawn || observed.draw_scopes!=1){
                reject(Static1CaptureFailure::packet,at,packet.method,first_arg);return;
            }
            observed.attempted_reference=first_arg;
        }
        at+=4*(packet.count+1);++observed.packets;
    }
    if(at!=published || inside_scope || !drawn || observed.draw_scopes!=1){
        reject(Static1CaptureFailure::boundary,at,0,0);return;
    }
    auto actual=[&](std::uint32_t io){return observed.fifo[(io-consumed)/4];};
    observed.color_offset=actual(0x1030u);observed.depth_offset=actual(0x1034u);
    const auto fp_offset=actual(0x1200u)&~15u,vertex_offset=actual(0x1228u);
    // Both source windows must be backed, disjoint, and outside the two
    // allocated tile ranges. Validate the actual interleaved six 24-byte
    // vertex records and all fragment bytes against independent input.
    if(!local_backed(fp_offset,48) || !local_backed(vertex_offset,144) ||
       vertex_offset<depth_tile.offset+depth_tile.size || fp_offset<vertex_offset+144){
        reject(Static1CaptureFailure::source,0x11fcu,0x8e4u,fp_offset);return;
    }
    for(std::size_t i=0;i<observed.source.fp_bytes.size();++i){
        const auto b=static_cast<std::uint8_t>(m.read(std::uint64_t(Memory::rsx_local_base)+fp_offset+i,1));
        if(b!=static1_capture_expected_->fp_bytes[i]){
            reject(Static1CaptureFailure::source,0x11fcu,0x8e4u,static_cast<std::uint32_t>(i));return;
        }
        observed.source.fp_bytes[i]=b;
    }
    for(std::size_t i=0;i<observed.source.vertex_bytes.size();++i){
        const auto b=static_cast<std::uint8_t>(m.read(std::uint64_t(Memory::rsx_local_base)+vertex_offset+i,1));
        if(b!=static1_capture_expected_->vertex_bytes[i]){
            reject(Static1CaptureFailure::source,0x1224u,0x1680u,static_cast<std::uint32_t>(i));return;
        }
        observed.source.vertex_bytes[i]=b;
    }
    observed.failure=Static1CaptureFailure::none;
    observed.fp_offset=fp_offset;observed.vertex_offset=vertex_offset;
    static1_live_fifo_observation_=observed;
}
// State-only prefix of the already validated original attempted FIFO.
// The primary NV4097 method definitions distinguish the forty-two
// destination registers below from CLEAR_SURFACE and all draw effects.
// This stages raw metadata register writes only, including the actual
// repeated viewport words. No surface/raster state becomes executable.
bool Lv2Process::stage_static1_metadata_prefix(Static1MetadataPrefixState& next) const noexcept {
    if(!static1_live_fifo_observation_ || !static1_live_fifo_observation_->validated() ||
       !gcm_depth_tile_metadata_enabled_ || rsx_raster_state_)return false;
    const auto& observation=*static1_live_fifo_observation_;
    if(observation.guest_get!=0x1000u || observation.guest_put!=0x127cu || observation.guest_ref!=UINT32_MAX)return false;
    constexpr std::array<std::uint32_t,42> state_only{
        0x18c,0x194,0x198,0x1b4,0x1b8, // DMA binding
        0x200,0x204,0x208,0x20c,0x210,0x214,0x218,0x21c,0x220,0x22c, // surface metadata
        0x280,0x284,0x288,0x28c,0x2b8, // MRT pitch/offset and window
        0x310,0x324,0x370,0x394,0x398, // blend/masks/clip
        0x8c0,0x8c4,0xa00,0xa04, // scissor/viewport
        0xa20,0xa24,0xa28,0xa2c,0xa30,0xa34,0xa38,0xa3c, // viewport offset/scale
        0xa6c,0xa74,0x1d88,0x1d8c,0x1d90 // depth state, window, clear VALUES only
    };
    constexpr std::uint32_t stop=0x1124;
    next.input_get=observation.guest_get;next.published_put=observation.guest_put;next.guest_ref=observation.guest_ref;
    const auto word=[&](std::uint32_t io){return observation.fifo[(io-observation.guest_get)/4];};
    auto at=observation.guest_get;
    while(at<stop){
        const auto h=word(at),count=(h>>18)&0x7ffu,method=h&0x1ffcu;
        if(!count || (h&~0x1ffc1ffcu) || count>(stop-at-4u)/4u)return false;
        for(std::uint32_t i=0;i<count;++i){
            const auto reg=method+4u*i,value=word(at+4u+4u*i);
            if(std::find(state_only.begin(),state_only.end(),reg)==state_only.end())return false;
            auto at_reg=std::find_if(next.registers.begin(),next.registers.begin()+next.unique,
                [&](const Static1MetadataRegister& entry){return entry.method==reg;});
            if(at_reg==next.registers.begin()+next.unique){
                if(next.unique>=next.registers.size())return false;
                ++next.unique;at_reg->method=reg;
            }
            at_reg->value=value;++at_reg->writes;++next.writes;
        }
        ++next.packets;at+=4u*(count+1u);
    }
    const auto blocker_header=word(stop),blocker_value=word(stop+4u);
    if(at!=stop || next.unique!=state_only.size() || next.packets!=23 || next.writes!=50 ||
       blocker_header!=0x00041d94u || blocker_value!=0xf1u)return false;
    next.output_get=stop;next.blocker_io=stop;next.blocker_method=blocker_header&0x1ffcu;
    next.blocker_value=blocker_value;next.commits=1;
    return true;
}
bool Lv2Process::service_rsx_context(Memory& m) noexcept {
    if(gcm_depth_tile_metadata_enabled_ && rsx_raster_state_)return false;
    if(!rsx_context_) return true;
    auto& ctx=*rsx_context_;
    if(!m.covers(control,Memory::rsx_context_bytes) || !m.rsx_local_size()) return false;
    if(m.read(handlers,4)!=0 || m.read(handler_queue,4)!=ctx.queue ||
       m.read(driver+8,4)!=m.rsx_local_size() || m.read(driver+0x50,4)!=ctx.mode ||
       m.read(get,4)!=ctx.fifo_get || m.read(ref,4)!=ctx.fifo_ref) return false;
    const auto published=static_cast<std::uint32_t>(m.read(put,4));
    if(gcm_first_segment_) {
        const auto& g=*gcm_first_segment_;
        if(!m.covers(g.context,16) || !m.covers(g.callback,16) ||
           m.read(g.context,4)!=g.io+GcmFirstSegment::first_begin ||
           m.read(g.context+4,4)!=g.io+GcmFirstSegment::first_end ||
           m.read(g.context+12,4)!=g.callback ||
           m.read(g.callback,4)!=g.callback+8 || m.read(g.callback+4,4)!=0 ||
           m.read(g.callback+8,4)!=0x44000002 || m.read(g.callback+12,4)!=0x4e800020)
            return false;
        const auto current=m.read(g.context+8,4);
        if((current&3) || current<g.io+GcmFirstSegment::first_begin || current>g.io+GcmFirstSegment::first_end ||
           published>current-g.io || published>GcmFirstSegment::first_end)
            return false;
    }
    if(published==ctx.fifo_get)return true;
    // The host-only XRGB model supports one complete first batch. No
    // subsequent consumption, even while the selected RGB is pending.
    const auto* active_capture=active_xrgb_readback();
    const bool xrgb_second=(rsx_xrgb_sequential_frames_ || rsx_xrgb_repeatable_frames_) && active_capture &&
        active_capture->captured && !active_capture->pending;
    if(active_capture && (active_capture->pending || active_capture->captured) &&
       (!xrgb_second || !ready_xrgb_second_frame(m)))return false;
    auto* repeatable_target=rsx_xrgb_repeatable_frames_?next_repeatable_readback():nullptr;
    if(rsx_xrgb_repeatable_frames_ && !repeatable_target)return false;
    if((headless_flip_ && headless_flip_->pending) || (experimental_prefix_flip_ && experimental_prefix_flip_->pending))return false;
    if(!rsx_mapped_fifo_ || !ctx.fifo_ready || (published&3) || published<ctx.fifo_get ||
       published>Memory::rsx_io_limit || published-ctx.fifo_get>0x10000) return false;
    if(static1_capture_expected_){
        // Validation-only diagnostic. In particular, never enter the
        // raster path, even when every packet and source byte validates.
        // Compressed depth tile9 remains an execution blocker.
        inspect_static1_live_fifo(m,published,ctx.fifo_get,ctx.fifo_ref);
        if(static1_metadata_prefix_ && !static1_metadata_prefix_->commits){
            Static1MetadataPrefixState staged_prefix;
            if(stage_static1_metadata_prefix(staged_prefix) && m.data_prefix(get,4,true)==4 &&
               m.read(get,4)==staged_prefix.input_get && m.read(put,4)==staged_prefix.published_put &&
               m.read(ref,4)==staged_prefix.guest_ref){
                // Atomic, separately labelled state-only transaction.
                // No REF change, no complete batch publication counter,
                // no render/clear/write to any color or depth attachment.
                m.write(get,4,staged_prefix.output_get);
                ctx.fifo_get=staged_prefix.output_get;
                static1_metadata_prefix_=staged_prefix;
            }
        }
        // The first real CLEAR_SURFACE (at GET1124 if admitted above)
        // is deliberately refused. Capture-only default does not advance GET.
        return false;
    }
    if(rsx_idle_barrier_model_ && !rsx_idle_barrier_model_->committed){
        // Only the very first GCM publication with no execution history
        // or renderer installed can prove this empty pipeline. This
        // is not a fallback for real queued draw or asynchronous work.
        auto& model=*rsx_idle_barrier_model_;
        const auto start=ctx.fifo_get;
        const auto reject_idle=[&](std::uint32_t io,std::uint32_t header,std::uint32_t value){
            rsx_state_reject_=RsxStateReject{io,header,header&0xffffu,value,0,0};
            return false;
        };
        if(!gcm_first_segment_ || start!=GcmFirstSegment::first_begin || ctx.fifo_ref!=UINT32_MAX ||
           rsx_fifo_stats_.publishes || rsx_fifo_stats_.maps!=1 || rsx_fifo_stats_.resets!=1 || ctx.pending ||
           rsx_xrgb_clear_probe_ || point_renderer_ || rsx_point_bridge_ || rsx_xrgb_backend_label_model_ ||
           rsx_local_report_model_ || rsx_xrgb_headless_readback_ || headless_flip_ ||
           experimental_prefix_flip_ || (rsx_clear_state_ && rsx_clear_state_->clears))
            return reject_idle(start,0,0);
        // All six exact packets must belong to this single publication.
        // Freeze the complete bounded word stream before any mutation.
        constexpr std::array<std::uint32_t,6> headers{0x00041d6c,0x00041d70,0x00040064,
                                                     0x00040068,0x00041d6c,0x00041d70};
        std::array<std::uint32_t,6> args{};
        const auto offset=model.owned_index*16;
        for(std::size_t n=0;n<headers.size();++n){
            const auto io=start+static_cast<std::uint32_t>(n)*8;
            if(published<io || published-io<8)return reject_idle(io,0,0);
            const auto head=m.read_rsx_io_word(io),arg=m.read_rsx_io_word(io+4);
            if(!head || !arg || *head!=headers[n])return reject_idle(io,head.value_or(0),arg.value_or(0));
            if((n==0||n==2||n==4) && *arg!=offset)return reject_idle(io,*head,*arg);
            args[n]=*arg;
        }
        if(published!=start+48)return reject_idle(start+48,m.read_rsx_io_word(start+48).value_or(0),
                                                  published-start>52?m.read_rsx_io_word(start+52).value_or(0):0);
        const auto swap=[](std::uint32_t x){return (x&0xff00ff00u)|((x>>16)&0xffu)|((x&0xffu)<<16);};
        const auto released=swap(args[1]),acquired=args[3],final=swap(args[5]);
        // The modeled acquire can only observe the earlier staged label.
        // A mismatch is a refusal, never an artificial wake or timeout.
        if(released!=acquired)return reject_idle(start+24,headers[3],acquired);
        const auto destination=reports+offset;
        if(m.data_prefix(destination,16,true)!=16 || m.data_prefix(destination,16,false)!=16 ||
           m.data_prefix(get,4,true)!=4 || m.read(get,4)!=start || m.read(put,4)!=published ||
           m.read(ref,4)!=ctx.fifo_ref)return reject_idle(start,headers[0],offset);
        const auto before=static_cast<std::uint32_t>(m.read(destination,4));
        // Logical transaction commits the final write only (no guest
        // instruction observes the earlier staged state between commands).
        // No other label word, REF, IRQ or timing state changes.
        m.write(destination,4,final);
        m.write(get,4,published);ctx.fifo_get=published;
        model.committed=RsxIdleBarrierWitness{model.owned_index,before,released,acquired,final,published,published,ctx.fifo_ref};
        ++rsx_fifo_stats_.publishes;
        return true;
    }
    // Explicit diagnostic acquire prefix, distinct from the ordinary atomic
    // whole-batch path. Commit only the actual complete offset/acquire
    // packet after the caller-injected logical completion, then stop at
    // the still unsupported suffix. Never count a completed publication.
    if(rsx_indexed_wait_acquire_prefix_enabled_ && rsx_indexed_pending_flip_ && gcm_indexed_wait_flip_ea_){
        const auto start=ctx.fifo_get;
        const auto reject=[&](std::uint32_t io){
            const auto header=m.read_rsx_io_word(io).value_or(0u);
            const auto value=published-io>=8u?m.read_rsx_io_word(io+4u).value_or(0u):0u;
            rsx_state_reject_=RsxStateReject{io,header,header&0xffffu,value,0,0};
            return false;
        };
        if(!rsx_indexed_flip_completion_model_ || !rsx_indexed_flip_completion_model_->completed ||
           rsx_indexed_flip_completion_model_->acquired || published-start<=12u ||
           !valid_rsx_indexed_completion_context(m,true,published))return reject(start);
        auto& model=*rsx_indexed_flip_completion_model_;
        const auto& f=*rsx_indexed_pending_flip_;
        const auto end=start+12u;
        const RsxIndexedWaitAcquireWitness witness{ctx.id,start,end,published,ctx.fifo_ref,f.selected.id};
        // The entire validated acquire is a single prefix commit. No
        // write to the label or graphics attachments, no renderer callback.
        m.write(get,4,end);ctx.fifo_get=end;
        model.acquired=witness;
        rsx_indexed_pending_flip_.reset(); // immutable submission retained in model.completed
        return reject(end); // the remaining queued draw is unsupported
    }
    // Independent second-acquire *diagnostic prefix*. The genuine sixth
    // command buffer stays unsupported; only its complete initial wait
    // packet may retire, after the separately delivered logical event.
    if(rsx_indexed_second_wait_acquire_prefix_enabled_ && rsx_indexed_pending_flip_ && gcm_indexed_second_wait_flip_ea_){
        const auto start=ctx.fifo_get;
        const auto reject=[&](std::uint32_t io){
            const auto header=m.read_rsx_io_word(io).value_or(0u);
            const auto value=published>=io && published-io>=8u?m.read_rsx_io_word(io+4u).value_or(0u):0u;
            rsx_state_reject_=RsxStateReject{io,header,header&0xffffu,value,0,0};
            return false;
        };
        if(rsx_indexed_second_acquire_ || published-start!=777u*4u || !valid_rsx_indexed_second_completion_context(m,true,published) ||
           m.data_prefix(get,4,true)!=4u || m.read_rsx_io_word(start+12u)!=0x00040194u ||
           m.read_rsx_io_word(start+16u)!=0xfeed0000u)return reject(start);
        const auto& f=*rsx_indexed_pending_flip_;
        const auto end=start+12u;
        const RsxIndexedWaitAcquireWitness witness{ctx.id,start,end,published,ctx.fifo_ref,f.selected.id};
        // No reserved-slot/label/attachment mutation, renderer invocation,
        // REF change, or publication count. Only the exact wait prefix.
        m.write(get,4,end);ctx.fifo_get=end;
        rsx_indexed_second_acquire_=witness;
        rsx_indexed_pending_flip_.reset(); // prior durable second logical event retained
        return reject(end); // the whole following real draw suffix is refused
    }
    // A separate explicitly selected one-shot first indexed/font flip
    // submission. The previous whole draw/label publication is durable.
    // Accept ONLY the next complete two state restores + official SDK
    // append owned by this context. No generic fallback or completion.
    const bool indexed_second=rsx_indexed_second_draw_enabled_ && rsx_indexed_pending_flip_ &&
        gcm_indexed_wait_flip_ea_ && !rsx_indexed_second_draw_;
    // Validate the genuine preceding completion and the complete published
    // acquire. Retain the old owner, label and GET until whole draw commit.
    if(indexed_second){
        const auto start=ctx.fifo_get;
        if(published-start!=777u*4u || !valid_rsx_indexed_completion_context(m,true,published) ||
           !display_setup_->buffers[1] || !rsx_surface_state_->offset[4] || !rsx_surface_state_->pitch[4]){
            rsx_state_reject_=RsxStateReject{start,m.read_rsx_io_word(start).value_or(0u),0x64u,0,0,0};
            return false;
        }
    }
    if(rsx_indexed_flip_submission_enabled_ && rsx_indexed_backend_label_model_ &&
       rsx_indexed_backend_label_model_->committed && !indexed_second){
        const auto start=ctx.fifo_get;
        const auto reject_flip=[&](std::uint32_t io,std::uint32_t header,std::uint32_t value){
            rsx_state_reject_=RsxStateReject{io,header,header&0xffffu,value,0,0};
            return false;
        };
        const auto& model=*rsx_indexed_backend_label_model_;
        const bool second_flip=rsx_indexed_second_flip_submission_enabled_ && rsx_indexed_second_draw_ &&
            rsx_indexed_flip_completion_model_ && rsx_indexed_flip_completion_model_->completed &&
            rsx_indexed_flip_completion_model_->acquired && flip_append_ && flip_append_->commands==2;
        const unsigned buffer_id=second_flip?1u:0u;
        const auto& previous=second_flip?*rsx_indexed_second_draw_:*model.committed;
        if(second_flip){
            const auto& complete=rsx_indexed_flip_completion_model_->completed->submission;
            const auto& acquire=*rsx_indexed_flip_completion_model_->acquired;
            if(complete.selected.id!=0 || complete.context_id!=ctx.id || acquire.context_id!=ctx.id ||
               acquire.buffer_id!=0 || acquire.guest_put!=start || acquire.guest_ref!=ctx.fifo_ref ||
               previous.release.before!=complete.backend_value || previous.release.before!=1u ||
               previous.release.value!=2u || m.read(reports+0x10,4)!=0)
                return reject_flip(start,0,0);
        }
        if(rsx_indexed_pending_flip_ || !gcm_first_segment_ || !rsx_idle_barrier_model_ || !rsx_idle_barrier_model_->committed ||
           !rsx_indexed_metadata_ || !rsx_indexed_metadata_->reference_init || !rsx_raster_state_ ||
           !rsx_indexed_bridge_stats_ || rsx_indexed_bridge_stats_->committed_draws!=(second_flip?4u:2u) || !rsx_indexed_bridge_stats_->uncalibrated ||
           !rsx_font_bridge_stats_ || rsx_font_bridge_stats_->committed_draws!=(second_flip?2u:1u) || !rsx_font_bridge_stats_->uncalibrated ||
           !rsx_surface_state_ || !rsx_surface_state_->complete || !rsx_surface_state_->metadata_only_xrgb ||
           !rsx_surface_state_->format || (*rsx_surface_state_->format&0xffffu)!=0x145u ||
           !rsx_surface_state_->offset[0] || !rsx_surface_state_->pitch[0] || !display_setup_ || !display_setup_->buffers[buffer_id] ||
           !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done || flip_waiting_->resets!=(second_flip?2u:1u) ||
           flip_waiting_->completed_queries!=(second_flip?1u:0u) || !flip_append_ || flip_append_->commands!=(second_flip?2u:1u) || flip_append_->last_id!=buffer_id ||
           previous.context_id!=ctx.id || previous.output_get!=start || previous.release.index!=model.owned_index ||
           model.owned_index>=256 || model.owned_index==1 || model.owned_index==rsx_idle_barrier_model_->owned_index ||
           rsx_fifo_stats_.maps!=1 || rsx_fifo_stats_.resets!=1 || rsx_fifo_stats_.publishes!=(second_flip?4u:2u) || ctx.pending ||
           ctx.fifo_ref!=rsx_idle_barrier_model_->committed->guest_ref)
            return reject_flip(start,0,0);
        const auto& g=*gcm_first_segment_;
        const auto& surface=*rsx_surface_state_;
        const auto d=*display_setup_->buffers[buffer_id];
        auto raster=*rsx_raster_state_;
        auto indexed=*rsx_indexed_metadata_;
        auto& quality=*indexed.reference_init;
        // Exact fresh source-generation state: reference/ideal flags remain
        // sticky and font's real blend/depth transition must precede restore.
        if(quality.context_id!=ctx.id || !quality.uncalibrated_reference_init ||
           !quality.uncalibrated_dither_quantization || quality.raw[6]!=1u ||
           quality.raw[1]!=1u || quality.origin[1]!=RsxToggleOrigin::guest_packet ||
           quality.raw[3]!=0u || quality.origin[3]!=RsxToggleOrigin::guest_packet ||
           indexed.disable_toggles[1]!=1u || indexed.disable_toggles[3]!=0u || raster.depth_test!=0u ||
           raster.packets==UINT64_MAX || raster.writes==UINT64_MAX || indexed.packets==UINT64_MAX || indexed.writes==UINT64_MAX)
            return reject_flip(start,0,0);
        if(published-start!=24u || m.read(g.context+8,4)!=static_cast<std::uint64_t>(g.io)+published ||
           flip_append_->last_ea!=static_cast<std::uint64_t>(g.io)+start+16u ||
           !m.second_mmapper_rsx_io_backing(g.io,g.io_bytes) || !m.covers(static_cast<std::uint64_t>(g.io)+start,24u) ||
           m.rsx_io_offset(static_cast<std::uint64_t>(g.io)+start)!=start ||
           m.rsx_io_offset(static_cast<std::uint64_t>(g.io)+published-4u)!=published-4u ||
           m.data_prefix(get,4,true)!=4 || m.read(get,4)!=start || m.read(put,4)!=published || m.read(ref,4)!=ctx.fifo_ref)
            return reject_flip(start,0,0);
        const auto local=m.rsx_local_size();
        if(!d.width || !d.height || d.width>1280u || d.height>720u || d.pitch<d.width*4u ||
           d.offset!=*surface.offset[0] || d.pitch!=*surface.pitch[0] || d.width!=surface.width || d.height!=surface.height)
            return reject_flip(start+16u,0x0004feacu,buffer_id);
        const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height-1u)+static_cast<std::uint64_t>(d.width)*4u;
        const auto color=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
        const auto label=reports+16u*previous.release.index;
        if(d.offset>=local || span>local-d.offset || surface.color_span!=span ||
           m.data_prefix(color,span,false)!=span || m.data_prefix(label,16,false)!=16 ||
           m.read(label,4)!=previous.release.value)
            return reject_flip(start+16u,0x0004feacu,buffer_id);
        // Freeze the six actually published words. No inferred state,
        // synthesized FIFO traffic, or consumption of a valid-looking prefix.
        constexpr std::array<std::uint32_t,3> headers{0x00040a74u,0x00040310u,0x0004feacu};
        const std::array<std::uint32_t,3> args{1u,0u,buffer_id};
        for(unsigned n=0;n<headers.size();++n){
            const auto io=start+8u*n;
            const auto h=m.read_rsx_io_word(io),v=m.read_rsx_io_word(io+4u);
            if(!h || !v || *h!=headers[n] || *v!=args[n])
                return reject_flip(io,h.value_or(0),v.value_or(0));
        }
        if(!quality.write(1u,0u))return reject_flip(start+8u,headers[1],0u);
        raster.depth_test=1u;++raster.packets;++raster.writes;
        indexed.disable_toggles[1]=0u;++indexed.packets;++indexed.writes;
        const RsxIndexedPendingFlip pending{ctx.id,start,start+16u,published,published,ctx.fifo_ref,
            HeadlessFlipBuffer{buffer_id,d},previous.release.index,previous.release.value};
        // Whole transaction commits only the two actual restores and logical
        // submission. No label write, status DONE, capture, timing or present.
        m.write(get,4,published);ctx.fifo_get=published;
        rsx_raster_state_=raster;rsx_indexed_metadata_=indexed;
        rsx_indexed_pending_flip_=pending;++rsx_fifo_stats_.publishes;
        return true;
    }
    // Default transaction covers entire PUT batch. Explicit prefix
    // profile instead commits only one fully executed draw scope at a
    // time; unsupported later state leaves earlier committed GET intact.
    auto next_get=ctx.fifo_get+(indexed_second?12u:0u),next_ref=ctx.fifo_ref;
    auto staged=rsx_raster_state_;
    auto transform=rsx_transform_state_;
    auto parameters=rsx_shader_parameters_;
    auto vertex=rsx_vertex_arrays_;
    auto fragment=rsx_fragment_binding_;
    auto indexed=rsx_indexed_metadata_;
    bool index_seen=false,indexed_draw_planned=false;
    struct IndexedScope {
        RsxRasterState raster;RsxShaderParameters parameters;RsxVertexArrays vertex;
        RsxTransformState transform;RsxFragmentBinding fragment;RsxIndexedMetadata indexed;
        RsxTextureDescriptorMetadata texture;
        std::uint32_t inline_end;
    };
    std::array<IndexedScope,2> indexed_scopes{};
    unsigned indexed_scope_count=0;
    RsxFontMetadata font_metadata{};
    bool font_closed=false;
    std::optional<RsxIndexedBackendLabelWitness> indexed_backend_tail;
    const auto font_phase=[&](){return rsx_font_metadata_enabled_ && indexed_scope_count==2 && !font_closed;};
    std::uint32_t indexed_end_io=0;
    bool fragment_pending=false,fragment_seen=false;
    auto inline_model=rsx_inline_literal_model_;
    std::array<RsxInlineLiteralWrite,RsxInlineLiteralModel::max_transfers> inline_writes{};
    std::uint32_t inline_count=0,inline_words=0;
    auto texture=rsx_texture_metadata_;
    std::array<bool,16> texture_dirty{};
    std::array<bool,8> viewport_clip_written{};
    std::uint32_t texture_packets=0,texture_writes=0;
    auto surface=rsx_surface_state_;
    if(rsx_xrgb_clear_probe_)rsx_xrgb_clear_witness_.reset();
    auto report_model=rsx_local_report_model_;
    auto preserve_model=rsx_xrgb_preserve_storage_model_;
    auto backend_model=rsx_xrgb_backend_label_model_;
    const std::uint64_t xrgb_event_base=xrgb_second?report_model->committed_events:0;
    const std::uint32_t xrgb_clear_base=xrgb_second?report_model->committed_depth_clears:0;
    std::optional<RsxXrgbPriorFrame> xrgb_first_history;
    if(xrgb_second){
        xrgb_first_history=RsxXrgbPriorFrame{*report_model,*preserve_model,*backend_model->committed_release};
        report_model->ticks={};
        preserve_model->committed_clear.reset();
        backend_model->committed_release.reset();
    }
    bool new_backend_release=false;
    auto clear=rsx_clear_state_;
    auto generic_xrgb_clear=rsx_generic_xrgb_clear_model_;
    auto primitive=rsx_primitive_state_;
    std::optional<std::uint32_t> owned_texture_offset;
    std::uint32_t owned_texture_stage=0;
    std::uint32_t primitive_packets=0,primitive_writes=0,invalidations=0;
    enum class PointPhase { none,begun,batched,closed };
    std::optional<HeadlessFlipBuffer> queued_flip;
    std::optional<RsxXrgbReadbackFrame> queued_xrgb_readback;
    std::optional<RsxExperimentalHeadlessFrame> queued_experimental_flip;
    PointPhase point_phase=PointPhase::none;
    struct PointRange { std::uint32_t first,count; };
    std::array<PointRange,2> point_ranges{};
    std::uint32_t point_scopes=0,point_first=0,point_count=0,draw_mode=0,draw_begin_io=0;
    // Bounded descriptor table is selected by *committed ordinal*, not by
    // topology alone. All five final polygon scopes use primitive10. Only
    // the explicit host experiment can reach ordinal10 and beyond.
    struct PrefixDescriptor {std::uint32_t mode,first,count;RsxPointRenderer renderer;RsxDrawQuality quality;};
    constexpr auto verified=RsxDrawQuality::verified_host_reference;
    constexpr auto uncalibrated=RsxDrawQuality::uncalibrated_ideal_smooth;
    const std::array<PrefixDescriptor,14> prefix_descriptors{{
        {1,0,4,point_renderer_,verified},{2,4,4,prefix_line_renderer_,verified},
        {4,8,4,prefix_strip_renderer_,verified},{3,12,4,prefix_loop_renderer_,verified},
        {5,16,8,prefix_triangles_renderer_,verified},{6,24,8,prefix_triangle_strip_renderer_,verified},
        {7,32,8,prefix_triangle_fan_renderer_,verified},{9,40,8,prefix_quad_strip_renderer_,verified},
        {8,48,8,prefix_quads_renderer_,verified},{10,78,6,prefix_polygon_fill_renderer_,verified},
        {10,84,6,experimental_polygon_callbacks_.smooth,uncalibrated},
        {10,90,6,experimental_polygon_callbacks_.points,verified},
        {10,96,6,experimental_polygon_callbacks_.line,verified},
        {10,102,6,experimental_polygon_callbacks_.stipple,verified},
    }};
    const bool start_second=experimental_prefix_flip_ && experimental_prefix_flip_->two_frames &&
        experimental_prefix_flip_->completed==1 && experimental_prefix_flip_->submitted==1 &&
        experimental_prefix_flip_->front && experimental_prefix_flip_->front->selected.id==0 &&
        experimental_prefix_flip_->label_releases==1 && experimental_prefix_flip_->label_acquires==0 &&
        rsx_draw_prefix_ && rsx_draw_prefix_->display_buffer_index==0 && rsx_draw_prefix_->committed==14 &&
        ctx.fifo_get==0x1554u && published==0x1ab8u;
    const bool second_frame=start_second || (rsx_draw_prefix_ && rsx_draw_prefix_->display_buffer_index==1);
    const auto prefix_ordinal=rsx_draw_prefix_?(start_second?0u:rsx_draw_prefix_->committed):0u;
    const std::uint32_t expected_offset=second_frame?0x384000u:0u;
    bool label_offset_seen=false,label_acquired=false;
    const PrefixDescriptor* prefix_draw=nullptr;
    if(rsx_draw_prefix_ && prefix_ordinal<prefix_descriptors.size() &&
       (prefix_ordinal<10 || rsx_draw_prefix_->reference_mode==RsxPrefixMode::experimental_ideal_smooth)){
        const auto& candidate=prefix_descriptors[prefix_ordinal];
        if(candidate.renderer)prefix_draw=&candidate;
    }
    // Immutable clear plans: all validate against live guest backing;
    // no memory modifications until the entire PUT batch passes.
    struct ClearPlan {
        std::uint64_t color_base,depth_base;
        std::uint32_t color_pitch,depth_pitch,width,height,color_mask,zmask,color,zstencil;
    };
    std::array<ClearPlan,16> plans{};
    // The local no-draw model admits at most report0, one actual bounded
    // depth clear, and report1, in that order. This staged event list is
    // committed alongside the old clear transaction only on full success.
    constexpr std::uint64_t report_base=reports+0x1400;
    struct ModelWork {bool report;std::uint32_t index;};
    std::array<ModelWork,3> model_work{};
    std::uint32_t model_work_count=0;
    std::uint32_t clear_packets=0,clear_writes=0,plan_count=0;
    std::uint64_t color_pixels=0,depth_pixels=0;
    bool surface_dirty=false;
    std::uint32_t nops=0,refs=0,state_packets=0,state_writes=0,transform_packets=0,transform_writes=0,parameter_packets=0,parameter_writes=0,vertex_packets=0,vertex_writes=0,fragment_packets=0,fragment_writes=0,surface_packets=0,surface_writes=0;
    const auto reject=[&](std::uint32_t header,std::uint32_t method,std::uint32_t value){
        if(staged)rsx_state_reject_=RsxStateReject{next_get,header,method,value,state_packets,state_writes,transform_packets,transform_writes,parameter_packets,parameter_writes,vertex_packets,vertex_writes,fragment_packets,fragment_writes,surface_packets,surface_writes,surface && surface->complete,clear_packets,plan_count,color_pixels,depth_pixels,primitive_packets,primitive_writes,invalidations,staged->fragment_texture_invalidation_generation,staged->vertex_texture_invalidation_generation,texture_packets,texture_writes,texture?static_cast<std::uint32_t>(std::count_if(texture->slots.begin(),texture->slots.end(),[](const auto& t){return t.complete;})):0u,generic_xrgb_clear?generic_xrgb_clear->committed_clears:0u,generic_xrgb_clear?generic_xrgb_clear->committed_rgb_pixels:0u,generic_xrgb_clear?generic_xrgb_clear->committed_depth_pixels:0u,generic_xrgb_clear&&generic_xrgb_clear->raw_x_uncalibrated,staged->z_min_max_control,static_cast<std::uint32_t>(std::count_if(staged->viewport_clips.begin(),staged->viewport_clips.end(),[](const auto& clip){return clip.has_value();})),transform?transform->uploaded_instructions:0u,parameters?parameters->uploaded_constants:0u};
        if(staged){rsx_state_reject_->staged_inline_literal_transfers=inline_count;rsx_state_reject_->staged_inline_literal_words=inline_words;
            std::copy_n(inline_writes.begin(),inline_count,rsx_state_reject_->staged_inline_literals.begin());
            if(rsx_fragment_bind64_metadata_enabled_ && fragment_seen)rsx_state_reject_->staged_fragment_metadata=fragment;
            if(indexed)rsx_state_reject_->staged_indexed_metadata=indexed;
            if(rsx_font_metadata_enabled_ && indexed_scope_count==2)rsx_state_reject_->staged_font_metadata=font_metadata;}
        return false;
    };
    if(xrgb_second){
        // Consume the prior real wait only as part of this entire new
        // transaction: slot1 zero, offset/acquire exact, no partial GET advance.
        if(published-next_get<12 || m.read_rsx_io_word(next_get)!=0x00080064u ||
           m.read_rsx_io_word(next_get+4)!=0x10u || m.read_rsx_io_word(next_get+8)!=0u)
            return reject(0,0x64,0);
        next_get+=12;
    }
    if(report_model){
        if((report_model->context_id && *report_model->context_id!=ctx.id) ||
           m.read(driver+0x34,4)!=0x1400u)return reject(0,0x1800,0);
        report_model->context_id=ctx.id;
        // Both fixed records must be owned and exactly in their initialized
        // or already model-committed state. Do not repair guest changes or
        // use an arbitrary guest-selected DMA/report destination.
        for(unsigned i=0;i<2;++i){
            const auto entry=report_base+16*i;
            const auto prior=xrgb_second?xrgb_first_history->reports.ticks[i]:report_model->ticks[i];
            if(m.data_prefix(entry,16,false)!=16 || m.data_prefix(entry,16,true)!=16 ||
               m.read(entry,8)!=prior.value_or(UINT64_MAX) ||
               m.read(entry+8,4)!=0 || m.read(entry+12,4)!=(prior?0u:UINT32_MAX))
                return reject(0,0x1800,0);
        }
    }
    const auto set_state=[&](std::uint32_t method,std::uint32_t value) {
        // Only explicitly understood register words; no shader upload,
        // render target, draw, semaphore or flip execution.
        const bool finite=(value&0x7f800000u)!=0x7f800000u;
        auto& state=*staged;
        switch(method) {
            case 0x324: if(value&~0x01010101u)return false;state.color_mask=value;return true;
            case 0x370: if(value&~0x0000fff0u)return false;state.mrt_mask=value;return true;
            case 0xa00: case 0xa04: {
                const auto origin=value&0xffffu,size=value>>16;
                if(!size || size>4096 || origin+size>4096)return false;
                (method==0xa00?state.viewport_horizontal:state.viewport_vertical)=value;return true;
            }
            case 0x394: case 0x398:
                if(!finite)return false;
                (method==0x394?state.clip_min:state.clip_max)=value;return true;
            case 0x1d90: state.clear_color=value;return true;
            case 0xa74: if(value>1)return false;state.depth_test=value;return true;
            case 0xa6c: if(value<0x200 || value>0x207)return false;state.depth_func=value;return true;
            default:
                if(method>=0xa20 && method<=0xa3c && !(method&3) && finite) {
                    state.viewport_transform[(method-0xa20)/4]=value;return true;
                }
                return false;
        }
    };
    const auto surface_method=[](std::uint32_t method){
        switch(method){
            case 0x194: case 0x18c: case 0x1b4: case 0x1b8: case 0x198:
            case 0x208: case 0x20c: case 0x210: case 0x214: case 0x218: case 0x21c:
            case 0x22c: case 0x280: case 0x284: case 0x288: case 0x28c:
            case 0x220: case 0x2b8: case 0x200: case 0x204: case 0x1d88:
                return true;
            default:return false;
        }
    };
    const auto validate_surface=[&](){
        if(!surface || !surface_dirty)return true;
        auto& state=*surface;
        // A DMA-only group can record actual local handles. Once any
        // descriptor word exists, require a complete validated descriptor;
        // no incomplete framebuffer is advertised or consumed.
        state.complete=false;
        if(!state.format && !state.target && !state.clip_h && !state.clip_v &&
           !state.window_offset && !state.shader_window &&
           std::none_of(state.pitch.begin(),state.pitch.end(),[](auto n){return n.has_value();}) &&
           std::none_of(state.offset.begin(),state.offset.end(),[](auto n){return n.has_value();})){
            surface_dirty=false;return true;
        }
        if(!state.format || !state.target || !state.clip_h || !state.clip_v ||
           !state.window_offset || !state.shader_window)return false;
        for(unsigned i=0;i<5;++i)if(!state.dma[i] || !state.pitch[i] || !state.offset[i])return false;
        const auto width=*state.clip_h>>16,height=*state.clip_v>>16,format=*state.format;
        // Linear single-sampled A8R8G8B8 and Z24S8 by default. The owned
        // XRGB probe admits only X8R8G8B8 + Z24S8, target A, origin 0.
        // SetSurface encodes floor(log2) dimensions; actual clip dimensions
        // define the surface extent, not the rounded format exponent.
        if(!width || !height || width>4095 || height>4095 || (*state.clip_h&0xffffu) || (*state.clip_v&0xffffu) ||
           (format&0xffffu)!=((rsx_xrgb_clear_probe_||state.metadata_only_xrgb)?0x0145u:0x0148u) || ((format>>16)&0xffu)!=static_cast<unsigned>(std::bit_width(width)-1) ||
           (format>>24)!=static_cast<unsigned>(std::bit_width(height)-1) || *state.target!=1 || *state.window_offset ||
           *state.shader_window!=(0x1000u|height))return false;
        const auto local=m.rsx_local_size();
        const auto backed=[&](unsigned i,std::uint64_t span){
            const auto off=*state.offset[i];
            return off<local && span<=local-off &&
                m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+off,span,false)==span;
        };
        // Inactive B/C/D remain placeholders, never writable surfaces. The
        // explicit XRGB first-frame profile requires the source-level
        // rsxtimestamp alias to active A; the old offset0 profile is intact.
        const auto inactive_offset=rsx_xrgb_clear_probe_?(xrgb_second?
            rsx_xrgb_headless_readback_->captured->selected.descriptor.offset:*state.offset[0]):0u;
        for(unsigned i=1;i<4;++i){
            // Single target A: the inactive slots have validated aligned
            // metadata only. Never read or write their backing.
            if(!backed(i,4) || (!state.metadata_only_xrgb &&
               (*state.pitch[i]!=64 || *state.offset[i]!=inactive_offset)))return false;
        }
        if(*state.pitch[0]<width*4 || *state.pitch[4]<width*4)return false;
        const auto color_span=static_cast<std::uint64_t>(*state.pitch[0])*(height-1)+width*4;
        const auto depth_span=static_cast<std::uint64_t>(*state.pitch[4])*(height-1)+width*4;
        if(!backed(0,color_span) || !backed(4,depth_span))return false;
        if(state.metadata_only_xrgb &&
           (m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*state.offset[0],color_span,true)!=color_span ||
            m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*state.offset[4],depth_span,true)!=depth_span))return false;
        const auto color=*state.offset[0],depth=*state.offset[4];
        if(color<depth+depth_span && depth<color+color_span)return false;
        state.width=width;state.height=height;
        state.color_span=static_cast<std::uint32_t>(color_span);state.depth_span=static_cast<std::uint32_t>(depth_span);
        state.complete=true;surface_dirty=false;return true;
    };
    const auto set_surface=[&](std::uint32_t method,std::uint32_t value){
        auto& state=*surface;
        std::optional<std::uint32_t>* field=nullptr;
        switch(method){
            case 0x194:field=&state.dma[0];break;case 0x18c:field=&state.dma[1];break;
            case 0x1b4:field=&state.dma[2];break;case 0x1b8:field=&state.dma[3];break;
            case 0x198:field=&state.dma[4];break;
            case 0x20c:field=&state.pitch[0];break;case 0x21c:field=&state.pitch[1];break;
            case 0x280:field=&state.pitch[2];break;case 0x284:field=&state.pitch[3];break;
            case 0x22c:field=&state.pitch[4];break;
            case 0x210:field=&state.offset[0];break;case 0x218:field=&state.offset[1];break;
            case 0x288:field=&state.offset[2];break;case 0x28c:field=&state.offset[3];break;
            case 0x214:field=&state.offset[4];break;
            case 0x208:{
                const bool metadata=rsx_xrgb_descriptor_metadata_enabled_ && !rsx_xrgb_clear_probe_ &&
                                    (value&0xffffu)==0x145u;
                if(!metadata && (value&0xffffu)!=(rsx_xrgb_clear_probe_?0x145u:0x148u))return false;
                state.format=value;state.metadata_only_xrgb=metadata;return true;
            }
            case 0x220:if(value!=1)return false;state.target=value;return true;
            case 0x200:case 0x204:
                if((value&0xffffu) || !(value>>16) || (value>>16)>4095)return false;
                (method==0x200?state.clip_h:state.clip_v)=value;return true;
            case 0x2b8:if(value)return false;state.window_offset=value;return true;
            case 0x1d88:if((value&~0xfffu)!=0x1000u || !(value&0xfffu))return false;state.shader_window=value;return true;
            default:return false;
        }
        for(unsigned i=0;i<5;++i){
            if(field==&state.dma[i]){
                if(value!=0xfeed0000u || !m.rsx_local_size())return false;
                *field=value;return true;
            }
            if(field==&state.pitch[i]){
                if(!value || (value&63u) || value>16384)return false;
                *field=value;return true;
            }
            if(field==&state.offset[i]){
                if((value&63u) || value>=m.rsx_local_size() || m.rsx_local_size()-value<4)return false;
                *field=value;return true;
            }
        }
        return false;
    };
    const auto texture_method=[](std::uint32_t method){
        if(method>=0x1840u && method<0x1880u && !(method&3u))return true;
        return method>=0x1a00u && method<0x1c00u && !(method&3u) &&
               ((method-0x1a00u)%32u)!=4u && ((method-0x1a00u)%32u)!=28u;
    };
    const auto validate_texture=[&](){
        if(!texture)return true;
        for(unsigned i=0;i<texture_dirty.size();++i){
            if(!texture_dirty[i])continue;
            auto& t=texture->slots[i];
            if(!t.offset || !t.format || !t.remap || !t.size0 || !t.size1 || !t.control || !t.filter || !t.wrap)return false;
            const auto width=*t.size0>>16,height=*t.size0&0xffffu,pitch=*t.size1&0xfffffu;
            const bool b8=t.format==0x0001a129u;
            if(b8 && (!font_phase() || i!=0 || width!=128 || height!=128 || pitch!=128 || t.remap!=0xaaffu || t.control!=0x80060000u || t.filter!=0x02052000u || t.wrap!=0x10010101u))return false;
            const auto bpp=b8?1u:4u;
            if(!width || !height || width>4096 || height>4096 || (*t.size1>>20)!=1u ||
               !pitch || pitch>16384 || (pitch&3u) || pitch<width*bpp)return false;
            const auto span=static_cast<std::uint64_t>(pitch)*(height-1u)+width*bpp;
            const auto local=m.rsx_local_size(),off=*t.offset;
            if(off>=local || span>local-off || m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+off,span,false)!=span)return false;
            t.width=width;t.height=height;t.pitch=pitch;t.read_span=static_cast<std::uint32_t>(span);t.complete=true;
            texture_dirty[i]=false;
        }
        return true;
    };
    // Bounded format-only FP layout decode. It does not interpret or run
    // shader operands. The open RSX compiler documents halfword-swapped
    // words, active source type2 inline literals, FLOW and END.
    struct InlineLayout {
        std::uint32_t bytes=0,required_temporaries=0,required_texcoords=0;
        bool full_metadata=true;
        std::array<bool,RsxInlineLiteralModel::max_program_slots> literal{};
    };
    const auto decode_inline_layout=[&](std::uint32_t base)->std::optional<InlineLayout>{
        const auto local=m.rsx_local_size();
        if((base&63u) || base>=local)return std::nullopt;
        InlineLayout layout;
        for(std::uint32_t slot=0;slot<layout.literal.size();){
            const auto off=static_cast<std::uint64_t>(base)+16u*slot;
            const auto ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+off;
            if(off>=local || local-off<16 || m.data_prefix(ea,16,false)!=16)return std::nullopt;
            std::array<std::uint32_t,4> w{};
            for(unsigned k=0;k<4;++k){const auto raw=static_cast<std::uint32_t>(m.read(ea+4*k,4));w[k]=(raw>>16)|(raw<<16);}
            if(w[2]&0x80000000u)return std::nullopt; // no flow control
            const auto op=(w[0]>>24)&63u;
            unsigned arity=0;
            switch(op){
                case 0x00:break;
                case 0x01:case 0x10:case 0x11:case 0x17:case 0x1a:case 0x1b:case 0x1c:case 0x1d:arity=1;break;
                case 0x02:case 0x03:case 0x05:case 0x06:case 0x08:case 0x09:case 0x3a:case 0x3b:arity=2;break;
                case 0x04:arity=3;break;
                case 0x0c:if(!font_phase())return std::nullopt;arity=2;break;
                default:return std::nullopt;
            }
            // The independently opted-in bind profile adds full precision
            // destination/source register metadata only. The literal-only
            // decoder retains its previous admission and does not execute.
            const auto dst=(w[0]>>1)&63u;
            const bool nodst=w[0]&0x40000000u;
            if((w[0]&0x00c00080u) || nodst!=(dst==63u))layout.full_metadata=false;
            if(!nodst && op!=0)layout.required_temporaries=std::max(layout.required_temporaries,dst+1u);
            bool literal=false;
            for(unsigned k=1;k<=arity;++k){
                const auto t=w[k]&3u;if(t==3u)return std::nullopt;literal=literal||t==2u;
                if(t==0){if(w[k]&0x100u)layout.full_metadata=false;
                    layout.required_temporaries=std::max(layout.required_temporaries,((w[k]>>2)&63u)+1u);
                }else if(t==1){const auto input=(w[0]>>13)&15u;
                    if(input>=4u && input<12u)layout.required_texcoords|=1u<<(input-4u);
                    else if(input>=12u && input!=14u)layout.full_metadata=false;
                }
            }
            ++slot;
            if(literal){
                if(slot>=layout.literal.size() || local-off<32 || m.data_prefix(ea+16,16,false)!=16)return std::nullopt;
                layout.literal[slot++]=true;
            }
            if(w[0]&1u){
                layout.bytes=16u*slot;
                const auto start=static_cast<std::uint64_t>(Memory::rsx_local_base)+base;
                if(layout.bytes>local-base || m.data_prefix(start,layout.bytes,false)!=layout.bytes || m.data_prefix(start,layout.bytes,true)!=layout.bytes)return std::nullopt;
                return layout;
            }
        }
        return std::nullopt;
    };
    const auto intersects=[](std::uint64_t a,std::uint64_t an,std::uint64_t b,std::uint64_t bn){return an&&bn&&a<b+bn&&b<a+an;};
    const auto inline_disjoint=[&](std::uint32_t base,std::uint32_t bytes){
        const auto at=static_cast<std::uint64_t>(Memory::rsx_local_base)+base;
        if(surface && surface->complete &&
           (intersects(base,bytes,*surface->offset[0],surface->color_span)||intersects(base,bytes,*surface->offset[4],surface->depth_span)))return false;
        if(indexed_second){
            const auto& d=rsx_indexed_pending_flip_->selected.descriptor;
            if(intersects(base,bytes,d.offset,static_cast<std::uint64_t>(d.pitch)*d.height))return false;
        }
        if(texture)for(const auto& t:texture->slots)if(t.complete && intersects(base,bytes,*t.offset,t.read_span))return false;
        for(std::uint32_t i=0;i<plan_count;++i){const auto& c=plans[i];
            const auto cn=static_cast<std::uint64_t>(c.color_pitch)*(c.height-1u)+4u*c.width;
            const auto dn=static_cast<std::uint64_t>(c.depth_pitch)*(c.height-1u)+4u*c.width;
            if((c.color_mask&&intersects(at,bytes,c.color_base,cn))||(c.zmask&&intersects(at,bytes,c.depth_base,dn)))return false;
        }
        return true;
    };
    while(next_get<published) {
        const auto word=m.read_rsx_io_word(next_get);
        if(!word)return reject(0,0,0);
        // A complete explicit SDK font tail may only follow the closed
        // third scope in the context that passed the initial idle barrier.
        // Match all four cache invalidations and the contiguous terminal
        // user-owned backend-label pair. No callback or live write occurs
        // here: the entire PUT and private renderer must succeed first.
        if(font_closed && rsx_indexed_backend_label_model_ && !indexed_backend_tail){
            const auto& model=*rsx_indexed_backend_label_model_;
            const auto start=next_get;
            if(model.committed.has_value()!=indexed_second || !rsx_idle_barrier_model_ || !rsx_idle_barrier_model_->committed ||
               !indexed || !indexed->reference_init || indexed->reference_init->context_id!=ctx.id ||
               rsx_fifo_stats_.publishes!=(indexed_second?3u:1u) || rsx_fifo_stats_.maps!=1 || rsx_fifo_stats_.resets!=1 ||
               ctx.fifo_get!=(indexed_second?rsx_indexed_pending_flip_->guest_get:rsx_idle_barrier_model_->committed->guest_get) || ctx.pending ||
               report_model || backend_model || queued_flip || indexed->cache_generation>UINT64_MAX-4 ||
               indexed->packets>UINT64_MAX-4 || indexed->writes>UINT64_MAX-4)
                return reject(*word,*word&0xffffu,0);
            constexpr std::array<std::uint32_t,6> headers{0x00041710u,0x00041714u,0x00041714u,0x00041714u,
                                                         0x00041d6cu,0x00041d70u};
            std::array<std::uint32_t,6> args{};
            for(unsigned n=0;n<headers.size();++n){
                next_get=start+8*n;
                if(next_get>=published)return reject(0,headers[n]&0xffffu,0);
                const auto h=m.read_rsx_io_word(next_get);
                if(!h)return reject(0,headers[n]&0xffffu,0);
                const auto method=*h&0xffffu;
                if(published-next_get<8)return reject(*h,method,0);
                const auto v=m.read_rsx_io_word(next_get+4);
                if(!v || *h!=headers[n] || (n<4 && *v!=0u) || (n==4 && *v!=16u*model.owned_index))
                    return reject(*h,method,v.value_or(0));
                args[n]=*v;
            }
            next_get=start+48;
            if(next_get!=published){
                const auto extra=m.read_rsx_io_word(next_get).value_or(0);
                return reject(extra,extra&0xffffu,published-next_get>=8?m.read_rsx_io_word(next_get+4).value_or(0):0u);
            }
            const auto at=reports+args[4];
            if(m.data_prefix(at,16,true)!=16 || m.data_prefix(at,16,false)!=16 ||
               m.data_prefix(get,4,true)!=4 || m.data_prefix(ref,4,true)!=4 ||
               m.read(get,4)!=ctx.fifo_get || m.read(put,4)!=published || m.read(ref,4)!=ctx.fifo_ref)
                return reject(headers[4],0x1d6cu,args[4]);
            // Same SDK byte permutation as the pre-existing independent
            // backend-label profile. These are actual queued words, never
            // a host-generated value or guest acknowledgement.
            const auto value=(args[5]&0xff00ff00u)|((args[5]>>16)&0xffu)|((args[5]&0xffu)<<16);
            if(indexed_second && (m.read(at,4)!=model.committed->release.value ||
               model.committed->release.value!=1u || value!=2u))return reject(headers[5],0x1d70u,args[5]);
            indexed->cache_generation+=4;indexed->packets+=4;indexed->writes+=4;
            indexed_backend_tail=RsxIndexedBackendLabelWitness{ctx.id,ctx.fifo_get,start,published,4u,
                RsxBackendLabelRelease{model.owned_index,args[5],static_cast<std::uint32_t>(m.read(at,4)),value}};
            continue;
        }
        if(indexed_draw_planned && *word && *word!=0x00040050u){
            // A second explicit indexed scope can only modify draw-local
            // inputs; attachment, textures and clear plans remain immutable.
            const auto method=*word&0xffffu;
            const bool scope_state=(method>=0x1680 && method<0x16c0) || (method>=0x1740 && method<0x1780) ||
                method==0x1e9c || method==0x1ea0 || method==0xb80 || method==0x1ff0 || method==0x1ff4 ||
                method==0x1ef8 || method==0x1efc || method==0x1f00 || method==0x6188 || method==0x8e4 ||
                method==0x1d60 || (method>=0xb40 && method<0xb60) || method==0x1478 || method==0x1714 ||
                method==0x1710 || method==0x181c || method==0x1808;
            const bool font_state=font_phase() && ((method>=0x1680 && method<0x16c0) || (method>=0x1740 && method<0x1780) ||
               method==0x1e9c || method==0x1ea0 || method==0xb80 || method==0x1ff0 || method==0x1ff4 || method==0x1ef8 ||
               method==0x8e4 || method==0x1d60 || method==0xb40 || method==0x1714 || method==0x1710 || method==0x1808 ||
               method==0x314 || method==0x320 || method==0x310 || method==0x374 || method==0xa74 ||
               (method>=0x1a00 && method<0x1a20) || method==0x1840);
            if(!font_state && (indexed_scope_count>=rsx_indexed_draw_limit_ || !scope_state))return reject(*word,method,0);
        }
        // The lookahead was already validated from actual FIFO words and
        // owned spans. Admit one complete authored draw plan only with
        // explicit renderer; no subsequent state mutation in this scope.
        if(rsx_indexed_renderer_ && indexed && index_seen && indexed_end_io>next_get && *word==0x00041808u){
            if(indexed_scope_count>=rsx_indexed_draw_limit_ || m.read_rsx_io_word(next_get+4)!=5u || !indexed->candidate_count)return reject(*word,0x1808,5);
            if(!staged || !parameters || !vertex || !transform || !fragment || fragment_pending || !texture || !texture->slots[0].complete)return reject(*word,0x1808,5);
            if(rsx_reference_init_ideal_rne_enabled_ &&
               (!indexed->reference_init || !indexed->reference_init->stage_draw(ctx.id,false)))return reject(*word,0x1808,5);
            indexed_scopes[indexed_scope_count++]={*staged,*parameters,*vertex,*transform,*fragment,*indexed,texture->slots[0],inline_count};
            indexed_draw_planned=true;next_get=indexed_end_io;
            if(rsx_indexed_draw_limit_>1){index_seen=false;fragment_seen=false;indexed_end_io=0;}
            continue;
        }
        // The new explicit profile accepts one contiguous canonical
        // bind/active-coordinate/control declaration in a publication.
        const auto fp_method=*word&0xffffu;
        if(fragment_pending && fp_method!=0x1d60u && (fp_method<0xb40u || fp_method>=0xb60u))
            return reject(*word,fp_method,published-next_get>=8?m.read_rsx_io_word(next_get+4).value_or(0):0u);
        if(surface_dirty && !surface_method(*word&0xffffu) && !validate_surface())
            return reject(*word,*word&0xffffu,0);
        if(texture && !texture_method(*word&0xffffu) && !validate_texture())return reject(*word,*word&0xffffu,0);
        if(font_phase()){
            const auto method=*word&0xffffu;
            if(method==0x314u || method==0x320u || method==0x310u || method==0x374u || method==0xa74u){
                const auto v=published-next_get>=8?m.read_rsx_io_word(next_get+4):std::nullopt;
                if(!v)return reject(*word,method,0);
                if(method==0x314u){if(published-next_get<12)return reject(*word,method,*v);const auto dst=m.read_rsx_io_word(next_get+8);
                    if(*word!=0x00080314u || *v!=0x03020302u || !dst || *dst!=0x03030303u || font_metadata.blend_src)return reject(*word,method,*v);
                    font_metadata.blend_src=*v;font_metadata.blend_dst=*dst;next_get+=12;continue;}
                auto* field=method==0x320u?&font_metadata.blend_equation:method==0x310u?&font_metadata.blend:method==0x374u?&font_metadata.logic:&font_metadata.depth;
                const auto expected=method==0x320u?0x80068006u:method==0x310u?1u:0u;
                if(*word!=(0x40000u|method) || *v!=expected || *field)return reject(*word,method,*v);
                // Earlier indexed draws already hold immutable state snapshots.
                // Keep final live state consistent with these accepted font packets.
                // The old gate-off metadata diagnostics still refuse without
                // changing live state; reference provenance keeps its own gate.
                if((rsx_font_renderer_ || rsx_reference_init_ideal_rne_enabled_) && (method==0x310u || method==0x374u)){
                    const auto n=method==0x310u?1u:3u;
                    if(!indexed || indexed->packets==UINT64_MAX || indexed->writes==UINT64_MAX)return reject(*word,method,*v);
                    if(rsx_reference_init_ideal_rne_enabled_ &&
                       (!indexed->reference_init || indexed->reference_init->context_id!=ctx.id || !indexed->reference_init->write(n,*v)))return reject(*word,method,*v);
                    indexed->disable_toggles[n]=*v;
                    ++indexed->packets;++indexed->writes;
                }
                if(rsx_font_renderer_ && method==0xa74u){
                    if(!staged || !set_state(method,*v))return reject(*word,method,*v);
                    ++state_packets;++state_writes;
                }
                *field=*v;next_get+=8;continue;
            }
            if(method==0x1808u){
                // Validate the entire upcoming font scope. The metadata-only
                // profile still refuses its actual BEGIN; only an independently
                // installed ideal renderer can stage this complete draw.
                if(*word!=0x00041808u || published-next_get<24 || m.read_rsx_io_word(next_get+4)!=8u ||
                   m.read_rsx_io_word(next_get+8)!=0x00041814u || m.read_rsx_io_word(next_get+12)!=0x0f000000u ||
                   m.read_rsx_io_word(next_get+16)!=0x00041808u || m.read_rsx_io_word(next_get+20)!=0u ||
                   font_metadata.blend_src!=0x03020302u || font_metadata.blend_dst!=0x03030303u || font_metadata.blend_equation!=0x80068006u ||
                   font_metadata.blend!=1u || font_metadata.logic!=0u || font_metadata.depth!=0u || !transform || !transform->start ||
                   *transform->start>=RsxTransformState::slots-2u || !parameters || parameters->input_mask!=0x109u || parameters->output_mask!=0x4021u ||
                   !fragment || !fragment->metadata_complete || fragment->program_bytes!=80u || fragment->declared_temporaries!=2u ||
                   fragment->required_texcoords!=1u || fragment->texcoord_controls[0]!=1u || !fragment->local_offset || !texture || !texture->slots[0].complete ||
                   texture->slots[0].format!=0x0001a129u || !texture->slots[0].offset || !vertex || !surface || !surface->complete)return reject(*word,method,8);
                font_metadata.validated_stage=1;
                const auto& atlas=texture->slots[0];
                if(!inline_disjoint(*fragment->local_offset,80u) || intersects(*atlas.offset,atlas.read_span,*surface->offset[0],surface->color_span) ||
                   intersects(*atlas.offset,atlas.read_span,*surface->offset[4],surface->depth_span))return reject(*word,method,8);
                for(unsigned k=0;k<inline_count;++k)if(intersects(*fragment->local_offset,80u,inline_writes[k].destination,4ull*inline_writes[k].word_count) ||
                   intersects(*atlas.offset,atlas.read_span,inline_writes[k].destination,4ull*inline_writes[k].word_count))return reject(*word,method,8);
                for(unsigned j=1;j<texture->slots.size();++j)if(texture->slots[j].complete)return reject(*word,method,8);
                font_metadata.validated_stage=2;
                for(unsigned j=0;j<3;++j)if(!transform->program[*transform->start+j])return reject(*word,method,8);
                font_metadata.validated_stage=3;
                for(unsigned j:{0u,3u,8u}){const auto& a=vertex->attributes[j];const auto expected=j==0?0xc32u:j==3?0x1042u:0x822u;
                    if(!a.offset || a.format!=expected || a.capacity<16u || !inline_disjoint(*a.offset,16*a.stride) || intersects(*a.offset,16ull*a.stride,*fragment->local_offset,80u))return reject(*word,method,8);
                    for(unsigned q:{0u,3u,8u})if(q<j){const auto& other=vertex->attributes[q];if(intersects(*a.offset,16ull*a.stride,*other.offset,16ull*other.stride))return reject(*word,method,8);}
                    for(unsigned k=0;k<inline_count;++k)if(intersects(*a.offset,16ull*a.stride,inline_writes[k].destination,4ull*inline_writes[k].word_count))return reject(*word,method,8);
                    if(m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*a.offset,16*a.stride,false)!=16*a.stride)return reject(*word,method,8);}
                if(rsx_reference_init_ideal_rne_enabled_ &&
                   (!indexed || !indexed->reference_init || !indexed->reference_init->stage_draw(ctx.id,true)))return reject(*word,method,8);
                font_metadata.validated_stage=4;font_metadata.vertices=16;font_metadata.quads=4;
                if(!rsx_font_renderer_)return reject(*word,method,8);
                font_closed=true;next_get+=24;continue;
            }
        }
        if(texture && ((*word&0xffffu)==0x1808u || (*word&0xffffu)==0x1814u ||
                       (*word&0xffffu)==0x1824u || (*word&0xffffu)==0xfeacu))
            return reject(*word,*word&0xffffu,published-next_get>=8?m.read_rsx_io_word(next_get+4).value_or(0):0);
        if(surface && surface->metadata_only_xrgb &&
           (((*word&0xffffu)==0x1d94u && !generic_xrgb_clear) || (*word&0xffffu)==0x1808u ||
            (*word&0xffffu)==0x1814u || (*word&0xffffu)==0x1824u || (*word&0xffffu)==0xfeacu))
            return reject(*word,*word&0xffffu,published-next_get>=8?m.read_rsx_io_word(next_get+4).value_or(0):0);
        if(inline_model && ((*word&0xffffu)==0x1808u || (*word&0xffffu)==0x1814u ||
                            (*word&0xffffu)==0x1824u || (*word&0xffffu)==0xfeacu))
            return reject(*word,*word&0xffffu,published-next_get>=8?m.read_rsx_io_word(next_get+4).value_or(0):0);
        if(inline_model && (*word&0xffffu)==0x6188u){
            // Canonical SDK InlineTransfer: surfaces2D subchannel3 local
            // destination/Y32/pitch, then image-from-CPU subchannel5
            // single-row point, sizes and raw words. All five packets are
            // one bounded grammar; no generic subchannel or DMA fallback.
            const auto group_start=next_get;
            auto cursor=next_get;
            std::array<RsxInlineLiteralWrite,RsxInlineLiteralModel::max_transfers> group{};
            std::uint32_t count_group=0,words_group=0;
            const auto fail=[&](std::uint32_t io,std::uint32_t header,std::uint32_t value){next_get=io;return reject(header,header&0xffffu,value);};
            do{
                if(count_group>=group.size()-inline_count || published-cursor<48)return fail(cursor,m.read_rsx_io_word(cursor).value_or(0),0);
                std::array<std::uint32_t,12> h{};
                for(unsigned i=0;i<h.size();++i){const auto v=m.read_rsx_io_word(cursor+4*i);if(!v)return fail(cursor,0,0);h[i]=*v;}
                if(h[0]!=0x00046188u || h[1]!=0xfeed0000u)return fail(cursor,h[0],h[1]);
                if(h[2]!=0x0004630cu || (h[3]&63u))return fail(cursor+8,h[2],h[3]);
                if(h[4]!=0x00086300u || h[5]!=0xbu || h[6]!=0x10001000u)return fail(cursor+16,h[4],h[5]);
                const auto n=h[9]&0xffffu,padded=(n+1u)&~1u;
                if(h[7]!=0x000ca304u || h[8]>15u || (h[9]>>16)!=1u || h[9]!=h[10] || !n || n>4u)
                    return fail(cursor+28,h[7],h[8]);
                if(h[11]!=((padded<<18)|0xa400u) || 4u*padded>published-cursor-48u)return fail(cursor+44,h[11],padded);
                const auto dst=static_cast<std::uint64_t>(h[3])+4u*h[8];
                const auto local=m.rsx_local_size();
                if((dst&15u) || dst>=local || 4u*n>local-dst ||
                   m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+dst,4u*n,false)!=4u*n ||
                   m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+dst,4u*n,true)!=4u*n)return fail(cursor+8,h[2],h[3]);
                auto& w=group[count_group];w.destination=static_cast<std::uint32_t>(dst);w.word_count=n;
                for(unsigned i=0;i<padded;++i){const auto v=m.read_rsx_io_word(cursor+48+4*i);
                    if(!v || (i>=n && *v))return fail(cursor+44,h[11],v.value_or(0));
                    if(i<n)w.data[i]=*v;
                }
                ++count_group;words_group+=n;cursor+=48u+4u*padded;
            }while(cursor<published && m.read_rsx_io_word(cursor)==0x00046188u);
            // Bind metadata follows these parameter updates in the SDK.
            // Look ahead only for its actual local address; do NOT execute
            // or broaden the existing fragment-binding admission below.
            if(published-cursor<8 || m.read_rsx_io_word(cursor)!=0x000408e4u)return fail(cursor,cursor<published?m.read_rsx_io_word(cursor).value_or(0):0u,0);
            const auto binding=m.read_rsx_io_word(cursor+4);
            if(!binding || (*binding&3u)!=1u || (*binding&~0x1fffffffu))return fail(cursor,0x000408e4u,binding.value_or(0));
            const auto base=*binding&~3u;
            const auto layout=decode_inline_layout(base);
            if(!layout || !inline_disjoint(base,layout->bytes))return fail(group_start,0x00046188u,base);
            for(std::uint32_t i=0;i<count_group;++i){auto& w=group[i];
                if(w.destination<base || w.destination-base>=layout->bytes || !layout->literal[(w.destination-base)/16u] ||
                   w.word_count*4u>layout->bytes-(w.destination-base))return fail(group_start,0x00046188u,w.destination);
                w.program_offset=base;w.program_bytes=layout->bytes;
                for(std::uint32_t j=0;j<inline_count;++j){const auto& old=inline_writes[j];
                    if((intersects(w.destination,w.word_count*4u,old.destination,old.word_count*4u) && !(indexed_scope_count && rsx_indexed_draw_limit_>1 && j<indexed_scopes[indexed_scope_count-1].inline_end && base==old.program_offset && layout->bytes==old.program_bytes)) ||
                       ((base!=old.program_offset||layout->bytes!=old.program_bytes)&&intersects(base,layout->bytes,old.program_offset,old.program_bytes)))
                        return fail(group_start,0x00046188u,w.destination);
                }
                for(std::uint32_t j=0;j<i;++j)if(intersects(w.destination,w.word_count*4u,group[j].destination,group[j].word_count*4u))return fail(group_start,0x00046188u,w.destination);
            }
            if(count_group>UINT64_MAX-inline_model->committed_transfers || words_group>UINT64_MAX-inline_model->committed_words)return fail(group_start,0x00046188u,base);
            std::copy_n(group.begin(),count_group,inline_writes.begin()+inline_count);inline_count+=count_group;inline_words+=words_group;
            inline_model->committed_transfers+=count_group;inline_model->committed_words+=words_group;
            next_get=cursor;continue;
        }
        // A backend label is only a staged synchronous effect in this
        // explicit no-draw model, after the two report events and actual
        // RGB+Z/S clear. Require the complete canonical offset/release pair
        // in one publication and the caller-owned slot, never a guest-
        // selected arbitrary address. Any later rejection rolls it back.
        if(backend_model && (*word&0xffffu)==0x1d6cu){
            if(published-next_get<8)return reject(*word,0x1d6c,0);
            const auto arg=m.read_rsx_io_word(next_get+4);
            if(!arg)return reject(*word,0x1d6c,0);
            const auto offset=*arg;
            if(*word!=0x00041d6cu || (offset&15u) || offset>=0x1000u ||
               offset/16u!=backend_model->owned_index || backend_model->owned_index==1 ||
               backend_model->committed_release || !report_model || report_model->context_id!=ctx.id ||
               report_model->committed_events!=xrgb_event_base+3 || !report_model->ticks[1] || !preserve_model ||
               !preserve_model->committed_clear || !preserve_model->raw_x_uncalibrated || published-next_get<16)
                return reject(*word,0x1d6c,offset);
            const auto release_header=m.read_rsx_io_word(next_get+8);
            const auto encoded=m.read_rsx_io_word(next_get+12);
            if(!release_header || *release_header!=0x00041d70u || !encoded)
                return reject(*word,0x1d6c,offset);
            const auto destination=reports+offset;
            if(m.data_prefix(destination,16,true)!=16 || m.data_prefix(destination,16,false)!=16)
                return reject(*word,0x1d6c,offset);
            // PSL1GHT's backend-label encoding swaps logical byte 0 and
            // byte 2. This permutation is its own inverse.
            const auto value=(*encoded&0xff00ff00u)|((*encoded>>16)&0xffu)|((*encoded&0xffu)<<16);
            if(xrgb_second && (m.read(destination,4)!=xrgb_first_history->label.value || value==xrgb_first_history->label.value))
                return reject(*word,0x1d6c,offset);
            backend_model->committed_release=RsxBackendLabelRelease{backend_model->owned_index,*encoded,
                static_cast<std::uint32_t>(m.read(destination,4)),value};
            new_backend_release=true;
            next_get+=16;continue;
        }
        // The separately opted-in host-only XRGB scanout accepts only
        // the canonical, final flip actually enqueued by the guest import,
        // after this same complete report/clear/report/label transaction.
        // No guessed surface selection, completion signal or display timing.
        if(rsx_xrgb_headless_readback_ && (*word&0xffffu)==0xfeacu){
            std::optional<std::uint32_t> arg;
            if(published-next_get>=8)arg=m.read_rsx_io_word(next_get+4);
            const auto buffer_id=arg.value_or(UINT32_MAX);
            const auto& capture=repeatable_target?*repeatable_target:xrgb_second?rsx_xrgb_sequential_frames_->second:*rsx_xrgb_headless_readback_;
            if(*word!=0x0004feacu || !arg || published-next_get!=8 || queued_xrgb_readback ||
               capture.pending || capture.captured || !capture.rgb_pixels.empty() ||
               capture.reserved_pixels.size()!=RsxXrgbHeadlessReadback::max_rgb_bytes ||
               !new_backend_release || !backend_model || !backend_model->committed_release ||
               !report_model || report_model->context_id!=ctx.id || report_model->ticks[0]!=xrgb_event_base+1 ||
               report_model->ticks[1]!=xrgb_event_base+3 || report_model->committed_events!=xrgb_event_base+3 || model_work_count!=3 ||
               plan_count!=1 || !preserve_model || !preserve_model->committed_clear || !preserve_model->raw_x_uncalibrated ||
               point_scopes || point_phase!=PointPhase::none || !surface || !surface->complete ||
               !surface->format || (*surface->format&0xffffu)!=0x145u || !surface->offset[0] || !surface->pitch[0] ||
               !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done || !flip_append_ ||
               flip_append_->commands!=(rsx_xrgb_repeatable_frames_?rsx_fifo_stats_.publishes+1:(xrgb_second?2u:1u)) || !gcm_first_segment_ ||
               flip_append_->last_ea!=gcm_first_segment_->io+next_get || flip_append_->last_id!=buffer_id ||
               !display_setup_ || buffer_id>=display_setup_->buffers.size() || !display_setup_->buffers[buffer_id])
                return reject(*word,0xfeac,arg.value_or(0));
            const auto& d=*display_setup_->buffers[buffer_id];
            const auto& w=*preserve_model->committed_clear;
            const auto& label=*backend_model->committed_release;
            const auto local=m.rsx_local_size();
            const auto ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
            const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
            if(!d.width || !d.height || d.width>RsxXrgbHeadlessReadback::max_width || d.height>RsxXrgbHeadlessReadback::max_height ||
               d.pitch<d.width*4u || d.offset!=*surface->offset[0] || d.pitch!=*surface->pitch[0] ||
               d.width!=surface->width || d.height!=surface->height || surface->color_span!=span ||
               d.offset>=local || span>local-d.offset || m.data_prefix(ea,span,false)!=span ||
               w.command!=0xf3u || !w.x_storage_unknown || w.x || w.y || w.width!=d.width || w.height!=d.height ||
               w.color_offset!=d.offset || w.color_pitch!=d.pitch || w.rgb_mask!=0xffffffu || w.zmask!=UINT32_MAX ||
               preserve_model->committed_rgb_pixels!=static_cast<std::uint64_t>(d.width)*d.height)
                return reject(*word,0xfeac,buffer_id);
            if(xrgb_second){
                const auto& first=active_capture->captured->selected;
                const auto& a=first.descriptor;
                const auto aspan=static_cast<std::uint64_t>(a.pitch)*(a.height-1u)+static_cast<std::uint64_t>(a.width)*4u;
                const auto overlap=[&](std::uint64_t off,std::uint64_t n){return off<a.offset+aspan && a.offset<off+n;};
                if(buffer_id==first.id || overlap(d.offset,span) || overlap(w.depth_offset,surface->depth_span))
                    return reject(*word,0xfeac,buffer_id);
            }
            queued_xrgb_readback=RsxXrgbReadbackFrame{HeadlessFlipBuffer{buffer_id,d},next_get,published,published,next_ref,
                label.index,label.value,*report_model->ticks[0],*report_model->ticks[1],true,true};
            next_get+=8;continue;
        }
        // Exact observed tail after all fourteen correctly ordered live
        // draws, only in the separately installed experimental headless
        // profile. The original guest first disables polygon stipple,
        // then appends FLIP id0. Nothing skipped, no generic flip fallback.
        if(start_second && (next_get==0x16ccu || next_get==0x16d4u)){
            const auto arg=published-next_get>=8?m.read_rsx_io_word(next_get+4):std::nullopt;
            if(!arg || !m.covers(reports+0x10,16) || m.data_prefix(reports+0x10,16,false)!=16)
                return reject(*word,*word&0xffffu,arg.value_or(0));
            if(next_get==0x16ccu){
                if(*word!=0x00040064u || *arg!=0x10u || label_offset_seen)return reject(*word,0x64,*arg);
                label_offset_seen=true;
            }else{
                if(*word!=0x00040068u || *arg!=0u || !label_offset_seen || label_acquired ||
                   m.read(reports+0x10,4)!=*arg)return reject(*word,0x68,*arg);
                label_acquired=true;
            }
            next_get+=8;continue;
        }
        if(experimental_prefix_flip_ && rsx_draw_prefix_ && prefix_ordinal==14){
            auto& h=*experimental_prefix_flip_;
            const auto frame_id=second_frame?1u:0u;
            const auto tail=second_frame?0x1aa8u:0x1544u,flip_io=tail+8u,end=tail+16u;
            if(published-next_get<8u)return reject(*word,*word&0xffffu,0u);
            const auto arg=m.read_rsx_io_word(next_get+4);
            if(!arg)return reject(*word,*word&0xffffu,0u);
            const auto arg_value=*arg;
            if(ctx.fifo_get!=tail || published!=end || h.pending || h.submitted!=frame_id || h.completed!=frame_id ||
               (second_frame?(!h.two_frames || !h.front || h.front->selected.id!=0 || h.front_pixels.size()!=RsxExperimentalHeadlessFlipState::bytes ||
                   h.label_acquires!=1 || !h.first_surface_quality):bool(h.front) || !h.front_pixels.empty()) ||
               h.reserved_pixels.size()!=RsxExperimentalHeadlessFlipState::bytes)
                return reject(*word,*word&0xffffu,arg_value);
            if(next_get==tail){
                if(*word!=0x0004147cu || arg_value!=0u || !primitive || primitive->polygon_stipple!=1u)
                    return reject(*word,*word&0xffffu,arg_value);
                // The normal state parser below actually stages stipple=0.
            }else if(next_get==flip_io){
                if(*word!=0x0004feacu || arg_value!=frame_id || published-next_get!=8 || queued_experimental_flip ||
                   point_phase!=PointPhase::none || point_scopes || !primitive || primitive->polygon_stipple!=0u ||
                   !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
                   !flip_append_ || flip_append_->commands!=frame_id+1u || !gcm_first_segment_ ||
                   flip_append_->last_ea!=gcm_first_segment_->io+next_get || flip_append_->last_id!=arg_value ||
                   !display_setup_ || !display_setup_->buffers[arg_value] || !surface || !surface->complete)
                    return reject(*word,*word&0xffffu,arg_value);
                const auto& q=*rsx_draw_prefix_;
                if(q.reference_mode!=RsxPrefixMode::experimental_ideal_smooth || q.verified_prefix_draws!=10 ||
                   q.uncalibrated_draw_mask!=0x400u || q.surface_quality!=uncalibrated ||
                   q.first_uncalibrated_ordinal!=10u || q.first_uncalibrated_begin_io!=(second_frame?0x196cu:0x1408u) || q.display_buffer_index!=frame_id ||
                   q.experimental_model!=RsxExperimentalModel::ideal_area_integral_smooth_polygon_v1)
                    return reject(*word,0xfeac,arg_value);
                const auto& d=*display_setup_->buffers[arg_value];
                const auto base=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
                constexpr auto bytes=RsxExperimentalHeadlessFlipState::bytes;
                if(d.offset!=expected_offset || d.width!=RsxExperimentalHeadlessFlipState::width || d.height!=RsxExperimentalHeadlessFlipState::height ||
                   d.pitch!=5120 || d.offset!=*surface->offset[0] || d.pitch!=*surface->pitch[0] ||
                   d.width!=surface->width || d.height!=surface->height || surface->color_span!=bytes ||
                   d.offset>=m.rsx_local_size() || bytes>m.rsx_local_size()-d.offset || m.data_prefix(base,bytes,false)!=bytes)
                    return reject(*word,0xfeac,arg_value);
                queued_experimental_flip=RsxExperimentalHeadlessFrame{HeadlessFlipBuffer{arg_value,d},q,published,published,next_ref,next_get};
                next_get+=8;continue;
            }else return reject(*word,*word&0xffffu,arg_value);
        }
        if(headless_flip_ && *word==0x0004feacu){
            if(published-next_get<8)return reject(*word,0xfeac,0);
            const auto arg=m.read_rsx_io_word(next_get+4);
            if(!arg || queued_flip || point_scopes!=2 || point_phase!=PointPhase::closed ||
               !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
               !display_setup_ || *arg>=display_setup_->buffers.size() || !display_setup_->buffers[*arg] ||
               !surface || !surface->complete)return reject(*word,0xfeac,arg.value_or(0));
            const auto& d=*display_setup_->buffers[*arg];
            if(d.offset!=*surface->offset[0] || d.pitch!=*surface->pitch[0] ||
               d.width!=surface->width || d.height!=surface->height ||
               d.width>64 || d.height>64)return reject(*word,0xfeac,*arg);
            queued_flip=HeadlessFlipBuffer{*arg,d};next_get+=8;continue;
        }
        if(queued_flip && *word && *word!=0x00040050u)return reject(*word,*word&0xffffu,0);
        if(rsx_point_bridge_ && (point_phase==PointPhase::begun || point_phase==PointPhase::batched ||
                                 *word==0x00041808u || *word==0x00041814u)){
            if(published-next_get<8)return reject(*word,*word&0xffffu,0);
            const auto arg=m.read_rsx_io_word(next_get+4);
            if(!arg)return reject(*word,*word&0xffffu,0);
            if((point_phase==PointPhase::none || point_phase==PointPhase::closed) &&
               point_scopes<point_ranges.size() && *word==0x00041808u &&
               (rsx_draw_prefix_?(prefix_draw && *arg==prefix_draw->mode):*arg==(owned_triangle_bridge_?5u:1u))){
                draw_mode=*arg;draw_begin_io=next_get;
                if(!point_renderer_){rsx_point_bridge_->renderer_missing=true;return reject(*word,0x1808,*arg);}
                point_phase=PointPhase::begun;next_get+=8;continue;
            }
            if(point_phase==PointPhase::begun && *word==0x00041814u){
                point_first=*arg&0x00ffffffu;point_count=(*arg>>24)+1u;
                // The exact count/start for enlarged original scopes comes
                // from the selected ordinal. Earlier/owned four-vertex cap
                // and final range validation are preserved.
                if((prefix_draw && prefix_draw->count>4?(point_first!=prefix_draw->first || point_count!=prefix_draw->count):point_count>4) ||
                   (owned_triangle_bridge_ && point_count!=3u) ||
                   point_count>0x1000000u-point_first)return reject(*word,0x1814,*arg);
                point_phase=PointPhase::batched;next_get+=8;continue;
            }
            if(point_phase==PointPhase::batched && *word==0x00041808u && !*arg){
                point_ranges[point_scopes++]={point_first,point_count};
                point_phase=PointPhase::closed;next_get+=8;
                if(rsx_draw_prefix_)break; // complete END, never a partial packet
                continue;
            }
            return reject(*word,*word&0xffffu,*arg);
        }
        // Both point scopes use the same frozen state and attachments.
        // Between scopes only NOP and SET_REF; no flip or register change.
        if(point_phase==PointPhase::closed && *word && *word!=0x00040050u)
            return reject(*word,*word&0xffffu,0);
        if(!*word){++nops;next_get+=4;continue;}
        if(*word==0x00040050) {
            if(published-next_get<8)return reject(*word,0x50,0);
            const auto value=m.read_rsx_io_word(next_get+4);
            if(!value)return reject(*word,0x50,0);
            next_ref=*value;next_get+=8;++refs;continue;
        }
        // A single canonical unit-zero texture state sequence. The
        // standalone A8R8G8B8 nearest reference documents these fields.
        // Every packet is required before BEGIN and no state persists
        // from an earlier publication in this isolated owned model.
        if(owned_texture_bridge_ && point_phase==PointPhase::none &&
           (*word==0x00081a00u || (*word&0xffffu)==0x1a10u ||
            (*word&0xffffu)==0x1a18u || (*word&0xffffu)==0x1840u ||
            (*word&0xffffu)==0x1a0cu || (*word&0xffffu)==0x1a14u ||
            (*word&0xffffu)==0x1a08u || (*word&0xffffu)==0x0b40u)){
            constexpr std::array<std::uint32_t,8> heads{0x00081a00,0x00041a10,0x00041a18,0x00041840,0x00041a0c,0x00041a14,0x00041a08,0x00040b40};
            constexpr std::array<std::uint32_t,8> values{0,0xaae4,0x00020002,0x0010000c,0x80000000,0x01012000,0x00030303,1};
            if(published-next_get<8 || owned_texture_stage>=heads.size() || *word!=heads[owned_texture_stage])
                return reject(*word,*word&0xffffu,0);
            const auto arg=m.read_rsx_io_word(next_get+4);
            if(!arg)return reject(*word,*word&0xffffu,0);
            if(!owned_texture_stage){
                const auto fmt=published-next_get>=12?m.read_rsx_io_word(next_get+8):std::nullopt;
                if(!fmt || *fmt!=0x0001a529u || (*arg&3u) || *arg>=m.rsx_local_size() ||
                   20u>m.rsx_local_size()-*arg)return reject(*word,0x1a00,*arg);
                owned_texture_offset=*arg;next_get+=12;
            }else{
                if(*arg!=values[owned_texture_stage])return reject(*word,*word&0xffffu,*arg);
                next_get+=8;
            }
            ++owned_texture_stage;continue;
        }
        // Clip and cache are metadata only. Validate documented SDK flags;
        // never simulate a clip calculation or a cache read/flush.
        if(indexed && ((*word&0xffffu)==0x1478u || (*word&0xffffu)==0x1714u || (*word&0xffffu)==0x1710u)) {
            const auto cnt=(*word>>18)&0x7ffu,method=*word&0xffffu;
            const auto v=published-next_get>=8?m.read_rsx_io_word(next_get+4):std::nullopt;
            if(!v || cnt>(published-next_get-4)/4 || indexed->packets==UINT64_MAX || cnt>UINT64_MAX-indexed->writes)return reject(*word,method,v.value_or(0));
            if(method==0x1478u){
                if(*word!=0x00041478u || (*v>>24))return reject(*word,method,*v);
                for(unsigned n=0;n<6;++n)if(((*v>>(4*n))&15u)>2u)return reject(*word,method,*v);
                indexed->clip_planes=*v;
            }else{
                if(*word!=0x00041714u && *word!=0x400c1714u && *word!=0x00041710u)return reject(*word,method,*v);
                if(cnt>UINT64_MAX-indexed->cache_generation)return reject(*word,method,*v);
                for(unsigned n=0;n<cnt;++n)if(m.read_rsx_io_word(next_get+4+4*n)!=0u)return reject(*word,method,v.value_or(0));
                indexed->cache_generation+=cnt;
            }
            ++indexed->packets;indexed->writes+=cnt;next_get+=4+4*cnt;continue;
        }
        if(indexed && (*word&0xffffu)==0x181cu){
            // Local U16 descriptor only. Inspect an immediately following
            // canonical SDK triangle batch, but leave GET at the true BEGIN
            // refusal; no state or data commits unless the whole PUT succeeds.
            if(*word!=0x0008181cu || published-next_get<12)return reject(*word,0x181c,0);
            const auto off=m.read_rsx_io_word(next_get+4),dma=m.read_rsx_io_word(next_get+8);
            if(!off || !dma)return reject(*word,0x181c,0);
            const auto local=m.rsx_local_size();
            if(*dma!=0x10u || (*off&1u) || *off>=local || local-*off<2u || index_seen ||
               indexed->packets==UINT64_MAX || indexed->writes>UINT64_MAX-2 ||
               m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*off,2,false)!=2u)return reject(*word,0x181c,off.value_or(0));
            auto candidate=*indexed;
            candidate.index_offset=*off;candidate.index_dma=*dma;
            candidate.candidate_count=candidate.candidate_min=candidate.candidate_max=candidate.candidate_ranges=candidate.attribute_mask=0;
            auto cursor=next_get+12u;
            if(cursor<published && m.read_rsx_io_word(cursor)==0x00041808u){
                if(published-cursor<8 || m.read_rsx_io_word(cursor+4)!=5u || !vertex || !parameters || !parameters->input_mask || !*parameters->input_mask || (*parameters->input_mask&~0xffffu))return reject(*word,0x181c,*off);
                cursor+=8;
                std::uint32_t total=0,ranges=0;
                // One or more canonical index range packets, contiguous
                // ordinal from zero, at most 64 range words/16384 indices.
                while(cursor<published && m.read_rsx_io_word(cursor).value_or(0)!=0x00041808u){
                    const auto h=m.read_rsx_io_word(cursor).value_or(0),n=(h>>18)&0x7ffu;
                    if((h!=0x00041824u && h!=((n<<18)|0x40001824u)) || !n || n>64u-ranges || n>(published-cursor-4)/4)return reject(*word,0x181c,*off);
                    for(unsigned j=0;j<n;++j){const auto v=m.read_rsx_io_word(cursor+4+4*j);
                        if(!v || (*v&0xffffffu)!=total || (*v>>24)+1u>RsxIndexedMetadata::max_indices-total)return reject(*word,0x181c,*off);
                        total+=(*v>>24)+1u;}
                    ranges+=n;cursor+=4+4*n;
                }
                if(!total || total%3u || published-cursor<8 || m.read_rsx_io_word(cursor)!=0x00041808u || m.read_rsx_io_word(cursor+4)!=0u ||
                   2u*total>local-*off || m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*off,2u*total,false)!=2u*total || !inline_disjoint(*off,2u*total))return reject(*word,0x181c,*off);
                // None of the candidate input bytes may alias a pending FP
                // literal write. No reads through an arbitrary host pointer.
                const auto no_writes=[&](std::uint64_t base,std::uint64_t bytes){
                    for(unsigned k=0;k<inline_count;++k)if(intersects(base,bytes,inline_writes[k].destination,4u*inline_writes[k].word_count))return false;
                    return true;};
                if(!no_writes(*off,2u*total))return reject(*word,0x181c,*off);
                auto lo=UINT32_MAX,hi=0u;
                for(unsigned j=0;j<total;++j){
                    const auto idx=static_cast<std::uint32_t>(m.read(static_cast<std::uint64_t>(Memory::rsx_local_base)+*off+2u*j,2));
                    if(idx>=RsxIndexedMetadata::max_indices)return reject(*word,0x181c,*off);
                    lo=std::min(lo,idx);hi=std::max(hi,idx);
                    for(unsigned a=0;a<16;++a)if(*parameters->input_mask&(1u<<a)){
                        const auto& v=vertex->attributes[a];
                        if(!v.offset || !v.format || !v.element_bytes || !v.stride || idx>=v.capacity)return reject(*word,0x181c,*off);
                        const auto address=static_cast<std::uint64_t>(*v.offset)+static_cast<std::uint64_t>(idx)*v.stride;
                        if(address>=local || v.element_bytes>local-address || !inline_disjoint(static_cast<std::uint32_t>(address),v.element_bytes) || !no_writes(address,v.element_bytes) ||
                           m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+address,v.element_bytes,false)!=v.element_bytes)return reject(*word,0x181c,*off);
                    }
                }
                candidate.candidate_count=total;candidate.candidate_min=lo;candidate.candidate_max=hi;candidate.candidate_ranges=ranges;candidate.attribute_mask=*parameters->input_mask;
                indexed_end_io=cursor+8u;
            }
            ++candidate.packets;candidate.writes+=2;*indexed=candidate;index_seen=true;
            next_get+=12;continue;
        }
        if(rsx_indexed_renderer_ && indexed){
            constexpr std::array<std::uint32_t,6> methods{0x183cu,0x310u,0x304u,0x374u,0x348u,0x328u};
            const auto t=std::find(methods.begin(),methods.end(),*word&0xffffu);
            if(t!=methods.end()){
                const auto v=published-next_get>=8?m.read_rsx_io_word(next_get+4):std::nullopt;
                if(*word!=(0x40000u|*t) || !v || *v || indexed->packets==UINT64_MAX || indexed->writes==UINT64_MAX)return reject(*word,*t,v.value_or(0));
                const auto n=static_cast<std::size_t>(t-methods.begin());
                if(rsx_reference_init_ideal_rne_enabled_ && (!indexed->reference_init || indexed->reference_init->context_id!=ctx.id ||
                   !indexed->reference_init->write(n,*v)))return reject(*word,*t,*v);
                indexed->disable_toggles[n]=0;
                ++indexed->packets;++indexed->writes;next_get+=8;continue;
            }
            if(rsx_reference_init_ideal_rne_enabled_ && ((*word&0xffffu)==0x300u || (*word&0xffffu)==0x36cu)){
                const auto method=*word&0xffffu,n=method==0x300u?6u:7u;
                const auto v=published-next_get>=8?m.read_rsx_io_word(next_get+4):std::nullopt;
                if(*word!=(0x40000u|method) || !v || !indexed->reference_init || indexed->reference_init->context_id!=ctx.id ||
                   !indexed->reference_init->write(n,*v) || indexed->packets==UINT64_MAX || indexed->writes==UINT64_MAX)return reject(*word,method,v.value_or(0));
                ++indexed->packets;++indexed->writes;next_get+=8;continue;
            }
        }
        // Older profiles retain their exact prior command admission.
        if(!staged)return false;
        const auto count=(*word>>18)&0x7ffu,method=*word&0xffffu;
        // The SDK DrawVertexArray emits exactly the NI invalidate packet
        // (three zero payloads); the single-register form is also defined.
        // The scoped renderer has no vertex cache to flush: retain explicit
        // invalidation epoch count, never fetch or acknowledge a draw.
        if(primitive && (*word==0x400c1714u || *word==0x00041714u)){
            if(count>(published-next_get-4)/4)return reject(*word,method,count);
            for(std::uint32_t i=0;i<count;++i){
                const auto value=m.read_rsx_io_word(next_get+4+4*i);
                if(!value || *value)return reject(*word,method,value.value_or(0));
            }
            ++primitive_packets;primitive_writes+=count;invalidations+=count;
            next_get+=4+4*count;continue;
        }
        // Only ordinary incrementing methods, no branches/non-increment,
        // reserved bits, or truncated packets.
        if((*word&0xe0030003u) || !count || count>(published-next_get-4)/4)
            return reject(*word,method,0);
        if(texture && texture_method(method)){
            const bool size1=method>=0x1840u && method<0x1880u;
            const auto slot=size1?(method-0x1840u)/4u:(method-0x1a00u)/32u;
            const auto field=size1?32u:(method-0x1a00u)%32u;
            auto& t=texture->slots[slot];
            const auto v=m.read_rsx_io_word(next_get+4);
            if(!v || count!=(field==0?2u:1u))return reject(*word,method,v.value_or(0));
            if(field==0){
                const auto f=m.read_rsx_io_word(next_get+8);
                // Local, 2D, no border/cube, linear normalized A8R8G8B8,
                // exactly one mip level. No compressed or main-memory path.
                if(!f || (*f!=0x0001a529u && !(font_phase()&&slot==0&&*f==0x0001a129u)) || (*v&3u) || *v>=m.rsx_local_size() ||
                   m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+*v,4,false)!=4)
                    return reject(*word,method,*v);
                t.offset=*v;t.format=*f;
            }else if(field==8){
                // No gamma, depth compare encoding within defined range,
                // repeat, mirror repeat, or clamp-to-edge in each axis.
                const auto axis=[](std::uint32_t x){return x>=1u && x<=3u;};
                if((*v&~0xf00f0f0fu) || (*v>>28)>7 || !axis(*v&15u) ||
                   !axis((*v>>8)&15u) || !axis((*v>>16)&15u))return reject(*word,method,*v);
                t.wrap=*v;
            }else if(field==12){
                // Enabled, minimum LOD zero, bounded max LOD field, no
                // anisotropy or unrecognized bits. Single-level metadata.
                if(!(*v&0x80000000u) || (*v&0x7ff8007fu))return reject(*word,method,*v);
                t.control=*v;
            }else if(field==16){
                // Explicit documented remap order and channel inputs;
                // each output selects zero, one or remap (not reserved3).
                if(*v&~0x1ffffu)return reject(*word,method,*v);
                for(unsigned bit=8;bit<=14;bit+=2)if(((*v>>bit)&3u)==3u)return reject(*word,method,*v);
                t.remap=*v;
            }else if(field==20){
                const auto min=(*v>>16)&15u,mag=(*v>>24)&15u,conv=(*v>>13)&3u;
                // Nearest/linear, no mip filtering or bias, documented
                // quincunx encodings; these are raw metadata, not sampling.
                if(!(font_phase()&&slot==0&&*v==0x02052000u) && ((*v&~0x0f0f7fffu) || (*v&0x1fffu) || (min!=1u&&min!=2u) ||
                   (mag!=1u&&mag!=2u) || (conv!=1u&&conv!=3u)))return reject(*word,method,*v);
                t.filter=*v;
            }else if(field==24){
                if(!(*v>>16) || (*v>>16)>4096 || !(*v&0xffffu) || (*v&0xffffu)>4096)return reject(*word,method,*v);
                t.size0=*v;
            }else if(field==32){
                if((*v>>20)!=1u || !(*v&0xfffffu) || (*v&0xfffffu)>16384 || (*v&3u))return reject(*word,method,*v);
                t.size1=*v;
            }else return reject(*word,method,*v);
            t.complete=false;texture_dirty[slot]=true;++texture_packets;texture_writes+=count;
            next_get+=4+4*count;continue;
        }
        if(report_model && method==0x1800u){
            // Exactly the SDK timestamp helper's ZPASS type1 and first two
            // local indices. No reports for alternate DMA banks, arbitrary
            // indices, unknown types, or nonincrement/multiword packets.
            const auto value=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !value || (*value!=0x01000000u && *value!=0x01000010u) ||
               model_work_count==model_work.size())return reject(*word,method,value.value_or(0));
            const std::uint32_t index=(*value&0x10u)?1u:0u;
            if((index==0 && (report_model->ticks[0] || report_model->ticks[1] ||
                             report_model->committed_events!=xrgb_event_base || report_model->committed_depth_clears!=xrgb_clear_base)) ||
               (index==1 && (!report_model->ticks[0] || report_model->ticks[1] ||
                             report_model->committed_events!=xrgb_event_base+2 || report_model->committed_depth_clears!=xrgb_clear_base+1)))
                return reject(*word,method,*value);
            report_model->ticks[index]=++report_model->committed_events;
            model_work[model_work_count++]={true,index};
            next_get+=8;continue;
        }
        // Old VP upload command stream: explicit validated load/start slot
        // then ordinary incrementing blocks of 4..32 words (complete 128-bit
        // instructions). Store raw microcode only; no decoding or execution,
        // no guessed program addresses, no masked/clipped overflow writes.
        if(transform && (method==0x1e9c || method==0x1ea0 || method==0xb80)) {
            if(method==0xb80) {
                if(!transform->load || !count || count>32 || count%4 ||
                   *transform->load>=RsxTransformState::slots ||
                   count/4>RsxTransformState::slots-*transform->load)
                    return reject(*word,method,count);
                for(std::uint32_t i=0;i<count/4;++i) {
                    RsxTransformState::Instruction inst{};
                    for(std::uint32_t j=0;j<4;++j) {
                        auto value=m.read_rsx_io_word(next_get+4+16*i+4*j);
                        if(!value)return reject(*word,method,0);
                        inst[j]=*value;
                    }
                    transform->program[*transform->load+i]=inst;
                }
                *transform->load+=count/4;
                transform->uploaded_instructions+=count/4;
            }else{
                if(count>(method==0x1e9c?2u:1u))return reject(*word,method,count);
                for(std::uint32_t i=0;i<count;++i) {
                    const auto value=m.read_rsx_io_word(next_get+4+4*i);
                    if(!value || *value>=RsxTransformState::slots)
                        return reject(*word,method+4*i,value.value_or(0));
                    (method+4*i==0x1e9c?transform->load:transform->start)=*value;
                }
            }
            ++transform_packets;transform_writes+=count;next_get+=4+4*count;continue;
        }
        // Preserve only explicit, bounded shader inputs and configuration.
        // Timeout is a requested register value, not a scheduler/timer.
        if(parameters && (method==0x1ff0 || method==0x1ff4 || method==0x1ef8 ||
                          method==0x1efc || method==0x1f00)) {
            if(method==0x1ff0 || method==0x1ff4 || method==0x1ef8) {
                const auto value=m.read_rsx_io_word(next_get+4);
                if(count!=1 || !value)return reject(*word,method,count);
                if(method==0x1ff0) {
                    if(*value&~0xffffu)return reject(*word,method,*value);
                    parameters->input_mask=*value;
                }else if(method==0x1ff4) {
                    if(*value&~0x003fffffu)return reject(*word,method,*value);
                    parameters->output_mask=*value;
                }else{
                    if(*value!=0x0020ffffu && *value!=0x0030ffffu)return reject(*word,method,*value);
                    parameters->requested_timeout=*value;
                }
            }else{
                // PSL1GHT uploads a load register followed by complete
                // vectors, up to 32 data words. The data port also supports
                // a complete-vector block with an already explicit load.
                // Unlike microcode, constant writes are indexed by load +
                // register word offset; they do not advance the load.
                const std::uint32_t first=method==0x1efc?1u:0u;
                const auto words=count-first;
                if(words>32 || words%4)return reject(*word,method,count);
                if(first){
                    const auto value=m.read_rsx_io_word(next_get+4);
                    if(!value || *value>=RsxShaderParameters::slots)return reject(*word,method,value.value_or(0));
                    parameters->constant_load=*value;
                }
                if(!parameters->constant_load ||
                   words/4>RsxShaderParameters::slots-*parameters->constant_load)
                    return reject(*word,method,count);
                for(std::uint32_t i=0;i<words/4;++i){
                    RsxShaderParameters::Constant vector{};
                    for(std::uint32_t j=0;j<4;++j){
                        const auto value=m.read_rsx_io_word(next_get+4+4*first+16*i+4*j);
                        if(!value)return reject(*word,method,0);
                        vector[j]=*value;
                    }
                    parameters->constants[*parameters->constant_load+i]=vector;
                }
                parameters->uploaded_constants+=words/4;
            }
            ++parameter_packets;parameter_writes+=count;next_get+=4+4*count;continue;
        }
        // Vertex arrays: a bounded metadata binding only. This profile
        // admits local-memory F32 and normalized packed U8x4, no instancing,
        // zero stride, main-memory array or draw/vertex fetch.
        const bool array_format=method>=0x1740 && method<=0x177c;
        const bool array_offset=method>=0x1680 && method<=0x16bc;
        if(vertex && (array_format || array_offset)){
            const auto first=(method-(array_format?0x1740u:0x1680u))/4;
            if(count>vertex->attributes.size()-first)return reject(*word,method,count);
            const auto check_backing=[&](RsxVertexArrayBinding& binding){
                if(!binding.offset || !binding.format)return false;
                const auto offset=*binding.offset,bytes=binding.element_bytes,local=m.rsx_local_size();
                if((offset&0x80000000u) || offset%binding.alignment || offset>=local || bytes>local-offset ||
                   m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+offset,bytes,false)!=bytes)return false;
                binding.capacity=1+(local-offset-bytes)/binding.stride;return true;
            };
            for(std::uint32_t i=0;i<count;++i){
                const auto value=m.read_rsx_io_word(next_get+4+4*i);
                if(!value)return reject(*word,method+4*i,0);
                auto& binding=vertex->attributes[first+i];
                if(array_format){
                    const auto type=*value&0xfu,components=(*value>>4)&0xfu,stride=(*value>>8)&0xffu,frequency=*value>>16;
                    if(frequency || !components || components>4 ||
                       (type!=2 && !(type==4 && components==4)))
                        return reject(*word,method+4*i,*value);
                    const auto alignment=type==2?4u:1u,element=components*alignment;
                    if(stride<element || stride%alignment)return reject(*word,method+4*i,*value);
                    binding.format=*value;binding.element_bytes=element;
                    binding.stride=stride;binding.alignment=alignment;
                    if(binding.offset && !check_backing(binding))return reject(*word,method+4*i,*value);
                }else{
                    binding.offset=*value;
                    if(!check_backing(binding))return reject(*word,method+4*i,*value);
                }
            }
            ++vertex_packets;vertex_writes+=count;next_get+=4+4*count;continue;
        }
        if(rsx_fragment_bind64_metadata_enabled_ && fragment &&
           (method==0x8e4u || method==0x1d60u || (method>=0xb40u && method<0xb60u))){
            const auto value=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !value)return reject(*word,method,count);
            if(method==0x8e4u){
                if(fragment_seen || (*value&63u)!=1u || (*value&~0x1fffffffu))return reject(*word,method,*value);
                const auto base=*value&~63u;
                const auto layout=decode_inline_layout(base);
                if(!layout || !layout->full_metadata || !inline_disjoint(base,layout->bytes))return reject(*word,method,*value);
                // Preserve lifetime counters but reset declaration metadata
                // for this new complete transaction only.
                const auto old_packets=fragment->packets,old_writes=fragment->writes;
                *fragment=RsxFragmentBinding{};fragment->packets=old_packets;fragment->writes=old_writes;
                fragment->address=*value;fragment->local_offset=base;fragment->program_bytes=layout->bytes;
                fragment->required_temporaries=std::max(2u,layout->required_temporaries);
                fragment->required_texcoords=layout->required_texcoords;
                fragment_pending=fragment_seen=true;
            }else if(method==0x1d60u){
                const auto num_regs=*value>>24;
                if(!fragment_pending || (*value&0xffffffu)!=0x440u || num_regs<fragment->required_temporaries || num_regs>64u)
                    return reject(*word,method,*value);
                for(unsigned i=0;i<fragment->texcoord_controls.size();++i)
                    if(bool(fragment->texcoord_controls[i])!=bool(fragment->required_texcoords&(1u<<i)))return reject(*word,method,*value);
                fragment->control=*value;fragment->declared_temporaries=num_regs;fragment->metadata_complete=true;
                fragment_pending=false;
            }else{
                const auto slot=(method-0xb40u)/4u;
                if(!fragment_pending || ! (fragment->required_texcoords&(1u<<slot)) || fragment->texcoord_controls[slot] || (*value&~0x11u))
                    return reject(*word,method,*value);
                fragment->texcoord_controls[slot]=*value;
            }
            ++fragment_packets;++fragment_writes;next_get+=8;continue;
        }
        // Old fragment-program binding: the raw local address word includes
        // location+1. Admit only the known 256-byte-aligned local fixture
        // subset with at least one full instruction backed. No scanning,
        // reading, translating or execution of microcode here.
        if(fragment && (method==0x8e4 || method==0x1d60)){
            const auto value=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !value)return reject(*word,method,count);
            if(method==0x8e4) {
                if((*value&0xffu)!=1u || (*value&~0x1fffffffu))
                    return reject(*word,method,*value);
                const auto offset=*value&~0xffu,local=m.rsx_local_size();
                if(offset>=local || local-offset<16 ||
                   m.data_prefix(static_cast<std::uint64_t>(Memory::rsx_local_base)+offset,16,false)!=16)
                    return reject(*word,method,*value);
                fragment->address=*value;fragment->local_offset=offset;
            }else{
                // Exact known full-precision two-temp control declaration.
                // No attempt to model shader control effects or timing.
                if(!fragment->address || *value!=0x02000440u)
                    return reject(*word,method,*value);
                fragment->control=*value;
            }
            ++fragment_packets;++fragment_writes;next_get+=8;continue;
        }
        if(surface && surface_method(method)){
            surface_dirty=true;surface->complete=false;
            for(std::uint32_t i=0;i<count;++i){
                const auto at=method+4*i;
                const auto value=m.read_rsx_io_word(next_get+4+4*i);
                if(!value || !set_surface(at,*value))return reject(*word,at,value.value_or(0));
            }
            ++surface_packets;surface_writes+=count;next_get+=4+4*count;continue;
        }
        if(clear && (method==0x1d94 || method==0x1d8c || method==0x8c0 || method==0x8c4 ||
                     method==0x32c || method==0xa70 || method==0x100)){
            if(method==0x8c0 || method==0x8c4){
                if(count>(method==0x8c0?2u:1u))return reject(*word,method,count);
                for(std::uint32_t i=0;i<count;++i){
                    const auto value=m.read_rsx_io_word(next_get+4+4*i);
                    if(!value || !(*value>>16) || (*value>>16)>4096 ||
                       (*value&0xffffu)+(*value>>16)>4096)return reject(*word,method+4*i,value.value_or(0));
                    (method+4*i==0x8c0?clear->scissor_h:clear->scissor_v)=*value;
                }
            }else{
                const auto value=m.read_rsx_io_word(next_get+4);
                if(count!=1 || !value)return reject(*word,method,count);
                if(method==0x1d8c)clear->zstencil=*value;
                else if(method==0x32c){
                    if(*value>0xff)return reject(*word,method,*value);
                    clear->stencil_mask=*value;
                }else if(method==0xa70){
                    if(*value>1)return reject(*word,method,*value);
                    clear->depth_mask=*value;
                }else if(method==0x100){
                    // The ClearSurface SDK emits this exact two-word NOP.
                    if(*value)return reject(*word,method,*value);
                    ++nops;next_get+=8;continue;
                }else{
                    // Fully validated local surface. The explicit XRGB
                    // profile has no calibrated storage rule for X and
                    // refuses every color clear before committing anything.
                    // Require explicit/default full color-write mask and
                    // depth mask1 for depth clears; no ambiguous partial
                    // mask interaction beyond clear command channel flags.
                    if(!surface || !surface->complete || !*value || (*value&~0xf3u) ||
                       (*value&1u && clear->depth_mask!=1) ||
                       (*value&0xf0u && (!staged->clear_color ||
                           staged->color_mask.value_or(0x01010101u)!=0x01010101u)) ||
                       plan_count==plans.size())return reject(*word,method,*value);
                    const auto x=clear->scissor_h&0xffffu,y=clear->scissor_v&0xffffu;
                    if(x>=surface->width || y>=surface->height)return reject(*word,method,*value);
                    const auto width=std::min(clear->scissor_h>>16,surface->width-x),
                               height=std::min(clear->scissor_v>>16,surface->height-y);
                    auto color_mask=((*value&0x80u)?0xff000000u:0u)|((*value&0x10u)?0x00ff0000u:0u)|
                                          ((*value&0x20u)?0x0000ff00u:0u)|((*value&0x40u)?0x000000ffu:0u);
                    const auto zmask=((*value&1u)?0xffffff00u:0u)|((*value&2u)?clear->stencil_mask:0u);
                    const auto color_pitch=*surface->pitch[0],depth_pitch=*surface->pitch[4];
                    const auto color_base=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[0]+static_cast<std::uint64_t>(y)*color_pitch+4*x;
                    const auto depth_base=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[4]+static_cast<std::uint64_t>(y)*depth_pitch+4*x;
                    const auto pixels=static_cast<std::uint64_t>(width)*height;
                    const auto backed=[&](std::uint64_t at,std::uint32_t pitch){
                        const auto span=static_cast<std::uint64_t>(height-1)*pitch+width*4;
                        return m.data_prefix(at,span,false)==span && m.data_prefix(at,span,true)==span;
                    };
                    if((color_mask && !backed(color_base,color_pitch)) || (zmask && !backed(depth_base,depth_pitch)) ||
                       color_pixels+depth_pixels+pixels*((color_mask?1u:0u)+(zmask?1u:0u))>32u*1024u*1024u)
                        return reject(*word,method,*value);
                    // Generic XRGB descriptor gate has an independent
                    // explicit preserve-old-X full F3 clear policy. Never
                    // write the high byte, never claim hardware X storage.
                    // Limit to full color/depth/stencil write masks and
                    // scissor rectangles entirely within the descriptor.
                    if(surface->metadata_only_xrgb){
                        if(!generic_xrgb_clear || *value!=0xf3u || color_mask!=UINT32_MAX || zmask!=UINT32_MAX ||
                           staged->color_mask!=0x01010101u ||
                           (clear->scissor_h>>16)!=width || (clear->scissor_v>>16)!=height ||
                           generic_xrgb_clear->committed_clears==UINT64_MAX ||
                           pixels>UINT64_MAX-generic_xrgb_clear->committed_rgb_pixels ||
                           pixels>UINT64_MAX-generic_xrgb_clear->committed_depth_pixels)
                            return reject(*word,method,*value);
                        color_mask&=0x00ffffffu;
                        ++generic_xrgb_clear->committed_clears;
                        generic_xrgb_clear->committed_rgb_pixels+=pixels;
                        generic_xrgb_clear->committed_depth_pixels+=pixels;
                        generic_xrgb_clear->raw_x_uncalibrated=true;
                    }
                    bool preserve_x_clear=false;
                    if(rsx_xrgb_clear_probe_ && color_mask){
                        const auto rgb_mask=color_mask&0x00ffffffu;
                        const RsxXrgbClearWitness witness{next_get,*surface->format,*value,x,y,width,height,
                            *surface->offset[0],*surface->offset[4],color_pitch,depth_pitch,rgb_mask,
                            staged->clear_color.value_or(0)&rgb_mask,zmask,clear->zstencil&zmask,true};
                        // Strict probe remains an uncommitted witness only.
                        // Separate, opt-in preserve-X policy accepts only the
                        // first full color/Z/S clear and full-scissor surface.
                        if(!preserve_model || !report_model || preserve_model->committed_clear ||
                           *value!=0xf3u || color_mask!=UINT32_MAX || zmask!=UINT32_MAX ||
                           x || y || width!=surface->width || height!=surface->height ||
                           (clear->scissor_h>>16)!=width || (clear->scissor_v>>16)!=height){
                            rsx_xrgb_clear_witness_=witness;
                            return reject(*word,method,*value);
                        }
                        // Preserve the actual old high byte, write only RGB.
                        // This is a declared storage policy, not hardware
                        // calibration. Keep the semantic taint even if a
                        // guest subsequently reads the deterministic bytes.
                        color_mask=rgb_mask;preserve_x_clear=true;
                        preserve_model->committed_clear=witness;
                        preserve_model->committed_rgb_pixels=pixels;
                        preserve_model->raw_x_uncalibrated=true;
                    }
                    if(report_model){
                        // This explicit no-draw first-pair model counts only
                        // one validated clear after report0. Full RGB is
                        // possible only via the separate preserve-X policy.
                        if((*value!=3u && !preserve_x_clear) || !report_model->ticks[0] || report_model->ticks[1] ||
                           report_model->committed_events!=xrgb_event_base+1 || report_model->committed_depth_clears!=xrgb_clear_base ||
                           model_work_count==model_work.size())return reject(*word,method,*value);
                        ++report_model->committed_depth_clears;
                        ++report_model->committed_events;
                        model_work[model_work_count++]={false,plan_count};
                    }
                    plans[plan_count++]={color_base,depth_base,color_pitch,depth_pitch,width,height,color_mask,zmask,
                                         staged->clear_color.value_or(0),clear->zstencil};
                    if(color_mask)color_pixels+=pixels;
                    if(zmask)depth_pixels+=pixels;
                }
            }
            ++clear_packets;clear_writes+=count;next_get+=4+4*count;continue;
        }
        // Bounded primitive-control state only; no BEGIN_END, DRAW_ARRAYS,
        // index fetch, rasterization or fallback topology interpretation.
        if(primitive && (method==0x1ee0 || method==0x3b8 || method==0x3bc || method==0x1db4 ||
                         method==0x1db8 || method==0x1838 || method==0x147c || method==0x1480 ||
                         method==0x1828 || method==0x182c)){
            if(method==0x1480){
                if(count!=32)return reject(*word,method,count);
                std::array<std::uint32_t,32> pattern{};
                for(unsigned i=0;i<32;++i){
                    const auto value=m.read_rsx_io_word(next_get+4+4*i);
                    if(!value)return reject(*word,method+4*i,0);
                    pattern[i]=*value;
                }
                primitive->polygon_stipple_pattern=pattern;
            }else{
                const auto value=m.read_rsx_io_word(next_get+4);
                if(count!=1 || !value)return reject(*word,method,count);
                switch(method){
                    case 0x1ee0:
                        // Positive finite FP32 point size, narrow <=64 px.
                        if(!*value || (*value&0x80000000u) || *value>0x42800000u)
                            return reject(*word,method,*value);
                        primitive->point_size=*value;break;
                    case 0x3b8:
                        // Fixed-point 1/8-pixel units, narrow <=64 px.
                        if(!*value || *value>512)return reject(*word,method,*value);
                        primitive->line_width=*value;break;
                    case 0x1db8: {
                        // Low16 factor, high16 pattern. Narrow factor 1..256.
                        const auto factor=*value&0xffffu;
                        if(!factor || factor>256)return reject(*word,method,*value);
                        primitive->line_stipple_pattern=*value;break;
                    }
                    case 0x1828:case 0x182c:
                        if(*value<0x1b00u || *value>0x1b02u)return reject(*word,method,*value);
                        (method==0x1828?primitive->front_polygon_mode:primitive->back_polygon_mode)=*value;break;
                    default:
                        if(*value>1)return reject(*word,method,*value);
                        if(method==0x3bc)primitive->line_smooth=*value;
                        else if(method==0x1db4)primitive->line_stipple=*value;
                        else if(method==0x1838)primitive->polygon_smooth=*value;
                        else primitive->polygon_stipple=*value;
                }
            }
            ++primitive_packets;primitive_writes+=count;next_get+=4+4*count;continue;
        }
        // NV4097 SHADE_MODEL is a single explicit register. Keep shading
        // execution outside this metadata-only admission.
        if(rsx_shade_model_metadata_enabled_ && method==0x368){
            const auto v=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !v || (*v!=0x1d00u && *v!=0x1d01u))return reject(*word,method,v.value_or(0));
            staged->shade_model=*v;
            ++state_packets;++state_writes;next_get+=8;continue;
        }
        // NV4097 FRONT_FACE is a single explicit register. No culling or
        // face classification is executed by this metadata-only gate.
        if(rsx_front_face_metadata_enabled_ && method==0x1834){
            const auto v=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !v || (*v!=0x900u && *v!=0x901u))return reject(*word,method,v.value_or(0));
            staged->front_face=*v;
            ++state_packets;++state_writes;next_get+=8;continue;
        }
        // NV4097 TEX_CACHE_CTL: explicit fragment/vertex invalidation
        // generations; no cache or texture read exists in this gate.
        if(rsx_texture_cache_metadata_enabled_ && method==0x1fd8){
            const auto v=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !v || (*v!=1u && *v!=2u))return reject(*word,method,v.value_or(0));
            auto& generation=*v==1u?staged->fragment_texture_invalidation_generation:
                                     staged->vertex_texture_invalidation_generation;
            if(generation==UINT64_MAX)return reject(*word,method,*v);
            ++generation;++state_packets;++state_writes;next_get+=8;continue;
        }
        // NV4097 ZMIN_MAX_CONTROL: SDK boolean fields at bits0/4/8.
        if(rsx_depth_control_metadata_enabled_ && method==0x1d78){
            const auto v=m.read_rsx_io_word(next_get+4);
            if(count!=1 || !v || (*v&~0x111u))return reject(*word,method,v.value_or(0));
            staged->z_min_max_control=*v;
            ++state_packets;++state_writes;next_get+=8;continue;
        }
        // SDK SetViewportClip emits one two-word origin-zero rectangle
        // at HORIZ(sel), then VERT(sel), with dimensions minus one. Admit
        // each distinct slot at most once in this bounded transaction.
        if(rsx_viewport_clip_metadata_enabled_ && method>=0x2c0u && method<=0x2f8u && !((method-0x2c0u)&7u)){
            const auto v=m.read_rsx_io_word(next_get+4),h=count==2?m.read_rsx_io_word(next_get+8):std::nullopt;
            const auto slot=(method-0x2c0u)/8u;
            if(count!=2 || !v || !h || viewport_clip_written[slot] || (*v&0xffffu) || (*h&0xffffu) ||
               (*v>>16)>4095u || (*h>>16)>4095u)return reject(*word,method,v.value_or(0));
            staged->viewport_clips[slot]=std::array<std::uint32_t,2>{*v,*h};viewport_clip_written[slot]=true;
            ++state_packets;state_writes+=2;next_get+=12;continue;
        }
        auto packet_state=*staged;
        for(std::uint32_t i=0;i<count;++i) {
            const auto at=method+4*i;
            const auto value=m.read_rsx_io_word(next_get+4+4*i);
            if(!value || !set_state(at,*value)) {
                *staged=packet_state; // report only completely staged packets
                return reject(*word,at,value.value_or(0));
            }
        }
        ++state_packets;state_writes+=count;next_get+=4+4*count;
    }
    if(font_phase())return reject(0,0x1808,8); // never commit a two-draw prefix
    if(rsx_indexed_backend_label_model_ && !rsx_indexed_backend_label_model_->committed &&
       indexed_draw_planned && (!font_closed || !indexed_backend_tail))return reject(0,0x1d6cu,0);
    if(indexed_second && (!indexed_draw_planned || !font_closed || !indexed_backend_tail || plan_count!=1u ||
       !surface || !surface->complete))return reject(0,0x1d6cu,0);
    if(indexed_draw_planned && indexed_scope_count!=rsx_indexed_draw_limit_)return reject(0,0x1808,5);
    if(surface_dirty && !validate_surface())return reject(0,0,0);
    if(texture && !validate_texture())return reject(0,0,0);
    if(fragment_pending || (fragment_seen && !inline_disjoint(*fragment->local_offset,fragment->program_bytes)))
        return reject(0,0x8e4,fragment->address.value_or(0));
    for(std::uint32_t i=0;i<inline_count;++i)if(!inline_disjoint(inline_writes[i].program_offset,inline_writes[i].program_bytes))return reject(0,0x6188,inline_writes[i].program_offset);
    if((xrgb_second || rsx_xrgb_repeatable_frames_) && !queued_xrgb_readback)return reject(0,0xfeac,0);
    if(point_phase==PointPhase::begun || point_phase==PointPhase::batched)return reject(0,0x1808,0);
    if(rsx_draw_prefix_ && point_phase!=PointPhase::closed && !queued_experimental_flip)return reject(0,0x1808,0);
    if(point_phase==PointPhase::closed){
        if(staged && staged->shade_model)return reject(0,0x368,*staged->shade_model);
        if(staged && staged->front_face)return reject(0,0x1834,*staged->front_face);
        if(surface && surface->metadata_only_xrgb)return reject(0,0x208,*surface->format);
        if(staged && (staged->fragment_texture_invalidation_generation || staged->vertex_texture_invalidation_generation))return reject(0,0x1fd8,0);
        if(texture)return reject(0,0x1a00,0);
        if(inline_model)return reject(0,0x6188,0);
        if(staged && staged->z_min_max_control)return reject(0,0x1d78,*staged->z_min_max_control);
        if(staged && std::any_of(staged->viewport_clips.begin(),staged->viewport_clips.end(),[](const auto& clip){return clip.has_value();}))return reject(0,0x2c0,0);
        if(second_frame){
            constexpr std::array<std::uint32_t,14> begins{0x1784,0x17c4,0x17fc,0x1834,0x1864,0x188c,0x18b4,0x18dc,0x1904,0x1934,0x196c,0x19a4,0x19d4,0x1a90};
            constexpr std::array<std::uint32_t,14> ends{0x179c,0x17dc,0x1814,0x184c,0x187c,0x18a4,0x18cc,0x18f4,0x191c,0x194c,0x1984,0x19bc,0x19ec,0x1aa8};
            if(prefix_ordinal>=begins.size() || published!=0x1ab8u || draw_begin_io!=begins[prefix_ordinal] ||
               next_get!=ends[prefix_ordinal] || ctx.fifo_get!=(prefix_ordinal?ends[prefix_ordinal-1]:0x1554u))
                return reject(0,0x1814,0);
        }
        // Narrow owned POINTS interface. All source and attachment spans
        // privately staged, never pass Memory or a live guest pointer.
        const bool prefix_large=prefix_draw && surface &&
            surface->width==1280 && surface->height==720 &&
            surface->pitch[0]==5120 && surface->pitch[4]==5120 &&
            surface->offset[0]==expected_offset && surface->offset[4]==0x708000u &&
            surface->color_span==1280u*720u*4u && surface->depth_span==1280u*720u*4u &&
            point_scopes==1 && point_ranges[0].count==prefix_draw->count &&
            point_ranges[0].first==prefix_draw->first;
        if(start_second && (!label_offset_seen || !label_acquired || !display_setup_ ||
           !display_setup_->buffers[0] || !display_setup_->buffers[1] ||
           *display_setup_->buffers[0]!=experimental_prefix_flip_->front->selected.descriptor ||
           display_setup_->buffers[1]->offset!=expected_offset || display_setup_->buffers[1]->width!=1280 ||
           display_setup_->buffers[1]->height!=720 || display_setup_->buffers[1]->pitch!=5120 ||
           !flip_waiting_ || flip_waiting_->done || flip_waiting_->completed_queries!=1 ||
           plan_count!=1 || plans[0].color_base!=Memory::rsx_local_base+expected_offset ||
           plans[0].depth_base!=Memory::rsx_local_base+0x708000u ||
           plans[0].color_mask!=0xffffffffu || plans[0].zmask!=0xffffff00u))
            return reject(0,0x1814,0);
        if(!surface || !surface->complete || (!prefix_large && (surface->width>64 || surface->height>64)) ||
           (rsx_draw_prefix_ && !prefix_large) ||
           !vertex || !fragment || !fragment->local_offset || !fragment->control || !primitive ||
           !primitive->point_size || !parameters || parameters->input_mask!=(owned_texture_bridge_?3u:9u) ||
           (owned_texture_bridge_ && (owned_texture_stage!=8 || !owned_texture_offset)) ||
           !transform || !transform->start || !transform->program[*transform->start] || !clear ||
           !staged || !staged->color_mask || *staged->color_mask!=0x01010101u ||
           (!prefix_large && (surface->color_span>1024*1024 || surface->depth_span>1024*1024)))
            return reject(0,0x1814,0);
        // The extra polygon descriptors require the actual explicitly
        // written mode/smoothing/stipple state before callback invocation.
        // Renderer independently revalidates the full source and targets.
        if(prefix_draw && prefix_ordinal>=10){
            const auto idx=prefix_ordinal-10;
            constexpr std::array<std::uint32_t,4> back{0x1b02u,0x1b00u,0x1b01u,0x1b02u};
            if(idx>=back.size() || primitive->back_polygon_mode!=back[idx] || primitive->front_polygon_mode ||
               primitive->polygon_smooth!=(idx==0?1u:0u) ||
               primitive->polygon_stipple!=(idx==3?std::optional<std::uint32_t>{1u}:second_frame?std::optional<std::uint32_t>{0u}:std::optional<std::uint32_t>{}) ||
               primitive->line_smooth!=0u || primitive->line_stipple!=0u || primitive->line_width!=8u ||
               primitive->point_size!=0x3f800000u)return reject(0,0x1814,0);
        }
        const auto color_base=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[0],
                   depth_base=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[4];
        const auto color_pitch=*surface->pitch[0],depth_pitch=*surface->pitch[4],row=surface->width*4;
        const auto color_n=surface->color_span,depth_n=surface->depth_span;
        const auto backed=[&](std::uint64_t at,std::uint64_t n,bool write){
            return m.data_prefix(at,n,write)==n;
        };
        const auto overlaps=[&](std::uint64_t at,std::uint64_t n){
            return (at<color_base+color_n && color_base<at+n) || (at<depth_base+depth_n && depth_base<at+n);
        };
        if(!backed(color_base,color_n,false) || !backed(color_base,color_n,true) ||
           !backed(depth_base,depth_n,false) || !backed(depth_base,depth_n,true))
            return reject(0,0x1814,0);
        struct PointSources {
            std::array<std::array<std::uint8_t,1024>,2> bytes{};
            std::array<std::span<const std::uint8_t>,16> attrs{};
        };
        std::array<PointSources,2> sources{};
        // Validate and freeze BOTH ranges before invoking any callback.
        for(std::uint32_t scope=0;scope<point_scopes;++scope){
            const auto [first,count]=point_ranges[scope];
            auto& [input_bytes,attrs]=sources[scope];
            for(unsigned j=0;j<2;++j){
                const auto index=j?(owned_texture_bridge_?1u:3u):0u;const auto& a=vertex->attributes[index];
                if(!a.format || !a.offset || (*a.format&0xffu)!=(j?(owned_texture_bridge_?0x22u:0x44u):0x32u) ||
                   first>=a.capacity || count>a.capacity-first)
                    return reject(0,0x1814,index);
                const auto at=static_cast<std::uint64_t>(Memory::rsx_local_base)+*a.offset+static_cast<std::uint64_t>(first)*a.stride;
                const auto n=static_cast<std::uint64_t>(count-1)*a.stride+a.element_bytes;
                if(n>input_bytes[j].size() || !backed(at,n,false) || overlaps(at,n))
                    return reject(0,0x1814,index);
                for(std::size_t k=0;k<n;++k)input_bytes[j][k]=static_cast<std::uint8_t>(m.read(at+k,1));
                attrs[index]={input_bytes[j].data(),static_cast<std::size_t>(n)};
            }
        }
        std::array<std::uint8_t,16> fp{};
        const auto fp_at=static_cast<std::uint64_t>(Memory::rsx_local_base)+*fragment->local_offset;
        if(!backed(fp_at,fp.size(),false) || overlaps(fp_at,fp.size()))return reject(0,0x8e4,*fragment->local_offset);
        for(std::size_t i=0;i<fp.size();++i)fp[i]=static_cast<std::uint8_t>(m.read(fp_at+i,1));
        std::array<std::uint8_t,20> texture_bytes{};
        if(owned_texture_bridge_){
            const auto at=static_cast<std::uint64_t>(Memory::rsx_local_base)+*owned_texture_offset;
            if(!backed(at,texture_bytes.size(),false) || overlaps(at,texture_bytes.size()))
                return reject(0,0x1a00,*owned_texture_offset);
            for(std::size_t i=0;i<texture_bytes.size();++i)texture_bytes[i]=static_cast<std::uint8_t>(m.read(at+i,1));
        }
        try{
            std::vector<std::uint8_t> color_bytes(color_n),depth_bytes(depth_n);
            for(std::size_t i=0;i<color_bytes.size();++i)color_bytes[i]=static_cast<std::uint8_t>(m.read(color_base+i,1));
            for(std::size_t i=0;i<depth_bytes.size();++i)depth_bytes[i]=static_cast<std::uint8_t>(m.read(depth_base+i,1));
            // Prior clear plans must target the exact current surface;
            // this bounded multi-draw profile cannot stage multiple surfaces.
            const auto private_paint=[&](std::span<std::uint8_t> bytes,std::uint64_t base,std::uint32_t pitch,
                                          std::uint64_t start,std::uint32_t plan_pitch,std::uint32_t width,
                                          std::uint32_t height,std::uint32_t mask,std::uint32_t value){
                if(!mask)return true;
                if(start<base || pitch!=plan_pitch)return false;
                const auto delta=start-base,x=delta%pitch,y=delta/pitch;
                if(x+static_cast<std::uint64_t>(width)*4>row || y+height>surface->height)return false;
                for(std::uint32_t yy=0;yy<height;++yy)
                    for(std::uint32_t xx=0;xx<width;++xx){
                        const auto at=static_cast<std::size_t>(delta+static_cast<std::uint64_t>(yy)*pitch+4*xx);
                        if(at>bytes.size() || bytes.size()-at<4)return false;
                        std::uint32_t old=0;for(unsigned i=0;i<4;++i)old=(old<<8)|bytes[at+i];
                        auto word=(old&~mask)|(value&mask);
                        for(unsigned i=0;i<4;++i){bytes[at+3-i]=static_cast<std::uint8_t>(word);word>>=8;}
                    }
                return true;
            };
            for(std::uint32_t i=0;i<plan_count;++i){
                const auto& plan=plans[i];
                if(!private_paint(color_bytes,color_base,color_pitch,plan.color_base,plan.color_pitch,plan.width,plan.height,plan.color_mask,plan.color) ||
                   !private_paint(depth_bytes,depth_base,depth_pitch,plan.depth_base,plan.depth_pitch,plan.width,plan.height,plan.zmask,plan.zstencil))
                    return reject(0,0x1d94,0);
            }
            // Check padding after EACH draw, before another renderer can
            // observe or repair invalid private writes.
            const auto padding_ok=[&](std::span<const std::uint8_t> bytes,std::uint64_t base,std::uint32_t pitch){
                for(std::uint32_t y=0;y+1<surface->height;++y)
                    for(std::uint32_t x=row;x<pitch;++x){
                        const auto off=static_cast<std::size_t>(y)*pitch+x;
                        if(bytes[off]!=m.read(base+off,1))return false;
                    }
                return true;
            };
            for(std::uint32_t scope=0;scope<point_scopes;++scope){
                const auto [first,count]=point_ranges[scope];
                const RsxPointDraw draw{*staged,*transform,*parameters,*vertex,*fragment,*surface,*clear,*primitive,
                                        first,count,sources[scope].attrs,fp,second_frame,
                                        owned_texture_bridge_?std::span<const std::uint8_t>{texture_bytes}:std::span<const std::uint8_t>{}};
                ++rsx_point_bridge_->renderer_calls;
                const auto renderer=prefix_draw?prefix_draw->renderer:point_renderer_;
                if(!renderer || !renderer(draw,color_bytes,depth_bytes)){
                    rsx_point_bridge_->renderer_refused=true;return reject(0,0x1814,0);
                }
                if(!padding_ok(color_bytes,color_base,color_pitch) || !padding_ok(depth_bytes,depth_base,depth_pitch)){
                    rsx_point_bridge_->padding_refused=true;return reject(0,0x1814,0);
                }
            }
            // All actual draws accepted; publish only active pitched rows.
            for(std::uint32_t y=0;y<surface->height;++y){
                m.copy(color_base+static_cast<std::uint64_t>(y)*color_pitch,
                    std::span<const std::uint8_t>(color_bytes).subspan(static_cast<std::size_t>(y)*color_pitch,row));
                m.copy(depth_base+static_cast<std::uint64_t>(y)*depth_pitch,
                    std::span<const std::uint8_t>(depth_bytes).subspan(static_cast<std::size_t>(y)*depth_pitch,row));
            }
            rsx_point_bridge_->committed_draws+=point_scopes;
        }catch(const std::bad_alloc&){return reject(0,0x1814,0);}
    }else if(indexed_draw_planned){
        // All draw-local snapshots were captured before later packet changes.
        // Execute only after the entire supported PUT has validated; all
        // draws share private attachments and no partial live commit exists.
        if(!rsx_indexed_renderer_ || !rsx_indexed_bridge_stats_ || !surface || !surface->complete ||
           !surface->metadata_only_xrgb || !generic_xrgb_clear || !texture || !texture->slots[0].complete || !clear ||
           report_model || backend_model || queued_flip || indexed_scope_count>UINT64_MAX-rsx_indexed_bridge_stats_->committed_draws)
            return reject(0,0x1808,5);
        const auto row=surface->width*4u,cp=*surface->pitch[0],dp=*surface->pitch[4];
        const auto cb=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[0],db=static_cast<std::uint64_t>(Memory::rsx_local_base)+*surface->offset[4];
        const auto cn=static_cast<std::uint64_t>(cp)*surface->height,dn=static_cast<std::uint64_t>(dp)*surface->height;
        const auto backed=[&](std::uint64_t at,std::uint64_t n,bool write){return m.data_prefix(at,n,write)==n;};
        const auto disjoint=[&](std::uint64_t at,std::uint64_t n){return !intersects(at,n,cb,cn)&&!intersects(at,n,db,dn);};
        // Require complete pitches including final row padding, bounded
        // private work, and no source/attachment overlap (including padding).
        if(cn>4u*1024u*1024u || dn>4u*1024u*1024u || intersects(cb,cn,db,dn)||!backed(cb,cn,false)||!backed(cb,cn,true)||!backed(db,dn,false)||!backed(db,dn,true))return reject(0,0x1808,5);

        if(indexed_second){
            const auto& first=rsx_indexed_pending_flip_->selected.descriptor;
            const auto& d=*display_setup_->buffers[1];
            const auto first_span=static_cast<std::uint64_t>(first.pitch)*first.height;
            const auto first_base=static_cast<std::uint64_t>(Memory::rsx_local_base)+first.offset;
            const auto& q=plans[0];
            if(d.width!=first.width || d.height!=first.height || d.pitch!=first.pitch ||
               d.offset!=*surface->offset[0] || d.pitch!=cp || d.width!=surface->width || d.height!=surface->height ||
               *surface->offset[4]!=*rsx_surface_state_->offset[4] || dp!=*rsx_surface_state_->pitch[4] ||
               intersects(cb,cn,first_base,first_span) || intersects(db,dn,first_base,first_span) ||
               q.color_base!=cb || q.depth_base!=db || q.width!=d.width || q.height!=d.height ||
               q.color_pitch!=cp || q.depth_pitch!=dp || q.color_mask!=0x00ffffffu || q.zmask!=0xffffffffu ||
               q.color!=0u || q.zstencil!=0xffffff00u)return reject(0,0x208u,0);
        }
        for(unsigned j=1;j<texture->slots.size();++j)if(texture->slots[j].complete)return reject(0,0x1a00,j);
        try{
            auto totals=*rsx_indexed_bridge_stats_;
            std::vector<std::uint8_t> colors(cn),depths(dn);
            const auto take=[&](std::uint64_t at,std::span<std::uint8_t> to){
                if(!backed(at,to.size(),false))return false;
                for(std::size_t n=0;n<to.size();++n)to[n]=static_cast<std::uint8_t>(m.read(at+n,1));
                return true;};
            const auto read_source=[&](std::uint32_t at,std::span<std::uint8_t> to,bool fp_source=false){
                if(!fp_source){for(unsigned j=0;j<inline_count;++j)if(intersects(at,to.size(),inline_writes[j].destination,4u*inline_writes[j].word_count))return false;}
                const auto ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+at;return disjoint(ea,to.size())&&take(ea,to);};
            if(!take(cb,colors)||!take(db,depths))return reject(0,0x1808,5);
            const auto original_color=colors,original_depth=depths;
            const auto paint=[&](std::span<std::uint8_t> buf,std::uint64_t base,std::uint32_t pitch,std::uint64_t start,std::uint32_t plan_pitch,std::uint32_t w,std::uint32_t h,std::uint32_t mask,std::uint32_t value){
                if(!mask)return true;
                if(start<base || pitch!=plan_pitch)return false;
                const auto delta=start-base;if(delta%pitch+4ull*w>row || delta/pitch+h>surface->height)return false;
                for(unsigned yy=0;yy<h;++yy)for(unsigned xx=0;xx<w;++xx){const auto at=delta+static_cast<std::uint64_t>(yy)*pitch+4u*xx;if(at+4>buf.size())return false;
                    std::uint32_t q=0;for(unsigned b=0;b<4;++b)q=(q<<8)|buf[at+b];q=(q&~mask)|(value&mask);for(unsigned b=0;b<4;++b)buf[at+3-b]=static_cast<std::uint8_t>(q>>(8*b));}return true;};
            for(unsigned j=0;j<plan_count;++j){const auto& q=plans[j];if(!paint(colors,cb,cp,q.color_base,q.color_pitch,q.width,q.height,q.color_mask,q.color)||!paint(depths,db,dp,q.depth_base,q.depth_pitch,q.width,q.height,q.zmask,q.zstencil))return reject(0,0x1d94,0);}
            for(unsigned scope_id=0;scope_id<indexed_scope_count;++scope_id){
                const auto& scope=indexed_scopes[scope_id];
                const auto& tex=scope.texture;
                if(!tex.offset || tex.format!=0x0001a529u || tex.width!=128u || tex.height!=128u || tex.pitch!=512u || tex.read_span!=65536u)return reject(0,0x1a00,0);
                std::vector<std::uint8_t> texels(tex.read_span);
                if(!read_source(*tex.offset,texels))return reject(0,0x1a00,0);
                const auto* s_staged=&scope.raster;const auto* s_parameters=&scope.parameters;const auto* s_vertex=&scope.vertex;
                const auto* s_transform=&scope.transform;const auto* s_fragment=&scope.fragment;const auto* s_indexed=&scope.indexed;
        if(!s_fragment->metadata_complete || !s_fragment->local_offset || !s_indexed->index_offset || s_indexed->attribute_mask!=0x105u ||
           s_indexed->candidate_max>=4096u || s_indexed->candidate_count%3u || !s_indexed->candidate_count ||
           s_staged->color_mask!=0x01010101u || s_staged->mrt_mask!=0u || s_staged->depth_test!=1u || clear->depth_mask!=1u || s_staged->depth_func!=0x201u ||
           s_staged->shade_model!=0x1d01u || s_staged->front_face!=0x901u || s_staged->z_min_max_control!=0x10u || s_indexed->clip_planes!=0u ||
           std::any_of(s_indexed->disable_toggles.begin(),s_indexed->disable_toggles.end(),[](auto v){return v!=0u;}) || !s_staged->viewport_horizontal || !s_staged->viewport_vertical ||
           s_staged->clip_min!=0u || s_staged->clip_max!=0x3f800000u || (*s_staged->viewport_horizontal&0xffffu) || (*s_staged->viewport_vertical&0xffffu) ||
           (*s_staged->viewport_horizontal>>16)!=surface->width || (*s_staged->viewport_vertical>>16)!=surface->height || surface->width>1280u || surface->height>720u ||
           !s_transform->start || *s_transform->start>=RsxTransformState::slots-11u || s_fragment->program_bytes!=640u ||
           !clear->scissor_h || !clear->scissor_v)
            return reject(0,0x1808,5);
        const auto bits=[](float v){return std::bit_cast<std::uint32_t>(v);};
        const auto x=static_cast<float>(surface->width)*0.5f,y=static_cast<float>(surface->height)*0.5f;
        const std::array<std::uint32_t,8> vp_expected{bits(x),bits(y),0x3f000000u,0,bits(x),bits(-y),0x3f000000u,0};
        for(unsigned j=0;j<8;++j)if(s_staged->viewport_transform[j]!=vp_expected[j])return reject(0,0xa20,0);
        // Viewport clip metadata must be absent or exact full viewport;
        // do not execute arbitrary uncalibrated clip regions.
        for(const auto& clip:s_staged->viewport_clips)if(clip&&(*clip!=std::array<std::uint32_t,2>{(surface->width-1u)<<16,(surface->height-1u)<<16}))return reject(0,0x2c0,0);
            std::vector<std::uint8_t> indices(s_indexed->candidate_count*2u),fp(s_fragment->program_bytes);
            std::array<std::vector<std::uint8_t>,16> attrs;std::array<std::span<const std::uint8_t>,16> views{};
            std::array<std::uint8_t,192> vp{};
            if(!read_source(*s_indexed->index_offset,indices)||!read_source(*s_fragment->local_offset,fp,true))return reject(0,0x1808,5);
            const auto vertices=s_indexed->candidate_max+1u;
            for(unsigned j:{0u,2u,8u}){const auto& a=s_vertex->attributes[j];if(!a.offset || !a.format || (*a.format&0xffu)!=(j==8?0x22u:0x32u) || vertices>a.capacity)return reject(0,0x181c,j);
                attrs[j].resize(static_cast<std::size_t>(vertices-1u)*a.stride+a.element_bytes);if(!read_source(*a.offset,attrs[j]))return reject(0,0x181c,j);views[j]=attrs[j];}
            for(unsigned j=0;j<12;++j){const auto& ins=s_transform->program[*s_transform->start+j];if(!ins)return reject(0,0x1e9c,j);
                for(unsigned k=0;k<4;++k)for(unsigned b=0;b<4;++b)vp[16*j+4*k+b]=static_cast<std::uint8_t>((*ins)[k]>>(24u-8u*b));}
            // Overlay only validated s_staged literal words into this private
            // program image, never into live VRAM before transaction commit.
            for(unsigned j=0;j<scope.inline_end;++j){const auto& w=inline_writes[j];
                if(w.program_offset!=*s_fragment->local_offset || w.program_bytes!=fp.size() || w.destination<*s_fragment->local_offset || w.destination-*s_fragment->local_offset+4u*w.word_count>fp.size())return reject(0,0x6188,0);
                for(unsigned k=0;k<w.word_count;++k)for(unsigned b=0;b<4;++b)fp[w.destination-*s_fragment->local_offset+4*k+b]=static_cast<std::uint8_t>(w.data[k]>>(24u-8u*b));}
            const auto staged_color=colors,staged_depth=depths;
            RsxIndexedRenderOutcome outcome{};const RsxIndexedDraw draw{*s_staged,*s_parameters,*s_vertex,*s_fragment,*surface,*clear,*s_indexed,tex,vertices,views,indices,vp,fp,texels};
            if(!rsx_indexed_renderer_(draw,colors,depths,outcome) || !outcome.uncalibrated || outcome.triangles!=s_indexed->candidate_count/3u || outcome.fp_calls!=outcome.depth_passes ||
               outcome.triangles>UINT64_MAX-totals.triangles || outcome.depth_passes>UINT64_MAX-totals.depth_passes || outcome.fp_calls>UINT64_MAX-totals.fp_calls)return reject(0,0x1808,5);
            for(unsigned yy=0;yy<surface->height;++yy){for(unsigned px=0;px<surface->width;++px){if(colors[yy*cp+4*px]!=staged_color[yy*cp+4*px] || depths[yy*dp+4*px+3]!=staged_depth[yy*dp+4*px+3])return reject(0,0x1808,5);}
                for(unsigned b=row;b<cp;++b)if(colors[yy*cp+b]!=original_color[yy*cp+b])return reject(0,0x1808,5);
                for(unsigned b=row;b<dp;++b)if(depths[yy*dp+b]!=original_depth[yy*dp+b])return reject(0,0x1808,5);}
                ++totals.committed_draws;totals.triangles+=outcome.triangles;totals.depth_passes+=outcome.depth_passes;totals.fp_calls+=outcome.fp_calls;totals.uncalibrated=true;
            }
            auto font_totals=rsx_font_bridge_stats_;
            if(font_closed){
                if(!font_totals || !rsx_font_renderer_ || !staged || !vertex || !transform || !fragment || !fragment->local_offset ||
                   font_metadata.validated_stage!=4 || staged->color_mask!=0x01010101u || staged->mrt_mask!=0u ||
                   staged->viewport_horizontal!=(surface->width<<16) || staged->viewport_vertical!=(surface->height<<16))return reject(0,0x1808,8);
                const auto& tex=texture->slots[0];
                if(!tex.offset || tex.format!=0x0001a129u || tex.read_span!=16384u)return reject(0,0x1808,8);
                std::vector<std::uint8_t> atlas(tex.read_span),fp(80),pos(192),col(256),uv(128);
                std::array<std::uint8_t,48> vp{};
                if(!read_source(*tex.offset,atlas)||!read_source(*fragment->local_offset,fp)||
                   !read_source(*vertex->attributes[0].offset,pos)||!read_source(*vertex->attributes[3].offset,col)||!read_source(*vertex->attributes[8].offset,uv))return reject(0,0x1808,8);
                for(unsigned j=0;j<3;++j){const auto& ins=transform->program[*transform->start+j];if(!ins)return reject(0,0x1808,8);
                    for(unsigned k=0;k<4;++k)for(unsigned b=0;b<4;++b)vp[16*j+4*k+b]=static_cast<std::uint8_t>((*ins)[k]>>(24u-8u*b));}
                const auto before_c=colors,before_z=depths;
                const RsxFontDraw draw{font_metadata,*staged,*vertex,*surface,*clear,tex,vp,fp,pos,col,uv,atlas};
                RsxFontRenderOutcome outcome{};
                if(!rsx_font_renderer_(draw,colors,depths,outcome) || !outcome.uncalibrated || outcome.quads!=4 ||
                   outcome.covered>65536 || outcome.transparent>outcome.covered || outcome.foreground!=outcome.covered-outcome.transparent ||
                   outcome.changed>outcome.foreground || depths!=before_z)return reject(0,0x1808,8);
                for(unsigned yy=0;yy<surface->height;++yy){
                    for(unsigned px=0;px<surface->width;++px)if(colors[yy*cp+4*px]!=before_c[yy*cp+4*px])return reject(0,0x1808,8);
                    for(unsigned b=row;b<cp;++b)if(colors[yy*cp+b]!=before_c[yy*cp+b])return reject(0,0x1808,8);
                }
                if(font_totals->committed_draws==UINT64_MAX || outcome.quads>UINT64_MAX-font_totals->quads ||
                   outcome.covered>UINT64_MAX-font_totals->covered || outcome.transparent>UINT64_MAX-font_totals->transparent ||
                   outcome.foreground>UINT64_MAX-font_totals->foreground || outcome.changed>UINT64_MAX-font_totals->changed)return reject(0,0x1808,8);
                ++font_totals->committed_draws;font_totals->quads+=outcome.quads;font_totals->covered+=outcome.covered;
                font_totals->transparent+=outcome.transparent;font_totals->foreground+=outcome.foreground;
                font_totals->changed+=outcome.changed;font_totals->uncalibrated=true;
            }
            for(unsigned yy=0;yy<surface->height;++yy){m.copy(cb+static_cast<std::uint64_t>(yy)*cp,std::span<const std::uint8_t>(colors).subspan(yy*cp,row));m.copy(db+static_cast<std::uint64_t>(yy)*dp,std::span<const std::uint8_t>(depths).subspan(yy*dp,row));}
            *rsx_indexed_bridge_stats_=totals;
            rsx_font_bridge_stats_=font_totals;
        }catch(const std::bad_alloc&){return reject(0,0x1808,5);}
    }else{
    // Every clear range, word and later packet is now validated. Apply in
    // stream order so overlapping sequential clear masks observe earlier
    // committed contents. Pixels outside the clip/scissor and pitch padding
    // are untouched. No allocation, shader execution or rendering.
    const auto apply_clear=[&](const ClearPlan& plan){
        const auto paint=[&](std::uint64_t base,std::uint32_t pitch,std::uint32_t mask,std::uint32_t value){
            if(!mask)return;
            for(std::uint32_t y=0;y<plan.height;++y)
                for(std::uint32_t x=0;x<plan.width;++x){
                    const auto at=base+static_cast<std::uint64_t>(y)*pitch+4*x;
                    const auto old=mask==UINT32_MAX?0u:static_cast<std::uint32_t>(m.read(at,4));
                    m.write(at,4,(old&~mask)|(value&mask));
                }
        };
        paint(plan.color_base,plan.color_pitch,plan.color_mask,plan.color);
        paint(plan.depth_base,plan.depth_pitch,plan.zmask,plan.zstencil);
    };
    if(report_model){
        // Commit in the actually validated event order. The guest remains
        // suspended throughout this transaction, and no fabricated event is
        // delivered by wait/poll. Count zero is the *no-draw model* sample
        // count, not a physical ZPASS measurement. The fourth word is zero.
        for(std::uint32_t i=0;i<model_work_count;++i){
            const auto work=model_work[i];
            if(work.report){
                const auto entry=report_base+16*work.index;
                m.write(entry,8,*report_model->ticks[work.index]);
                m.write(entry+8,4,0);m.write(entry+12,4,0);
            }else apply_clear(plans[work.index]);
        }
    }else{
        for(std::uint32_t i=0;i<plan_count;++i)apply_clear(plans[i]);
    }
    }
    if(new_backend_release){
        // Deferred until every packet in the full transaction validates and
        // the staged model clear/report effects above have executed.
        const auto& release=*backend_model->committed_release;
        m.write(reports+16u*release.index,4,release.value);
    }
    // Every program extent, literal slot, transfer and later command has
    // validated. No overlap with clear or texture footprints; apply raw
    // FIFO words only now, never the odd padding word or instructions.
    for(std::uint32_t i=0;i<inline_count;++i){const auto& w=inline_writes[i];
        for(unsigned j=0;j<w.word_count;++j)m.write(static_cast<std::uint64_t>(Memory::rsx_local_base)+w.destination+4*j,4,w.data[j]);
    }
    // The true indexed/font release follows all validated drawing and
    // literal effects, immediately before committing GET/REF and metadata.
    // The guest is suspended for this entire synchronous model operation.
    if(indexed_backend_tail){
        const auto& release=indexed_backend_tail->release;
        m.write(reports+16u*release.index,4,release.value);
        if(indexed_second){
            const auto& f=*rsx_indexed_pending_flip_;
            rsx_indexed_flip_completion_model_->acquired=RsxIndexedWaitAcquireWitness{ctx.id,ctx.fifo_get,ctx.fifo_get+12u,published,ctx.fifo_ref,f.selected.id};
            rsx_indexed_second_draw_=indexed_backend_tail;
            rsx_indexed_pending_flip_.reset();
        }else rsx_indexed_backend_label_model_->committed=indexed_backend_tail;
    }
    if(inline_model)rsx_inline_literal_model_=*inline_model;
    if(indexed)rsx_indexed_metadata_=*indexed;
    m.write(ref,4,next_ref);m.write(get,4,next_get);
    ctx.fifo_get=next_get;ctx.fifo_ref=next_ref;
    if(texture){texture->packets+=texture_packets;texture->writes+=texture_writes;rsx_texture_metadata_=*texture;}
    if(staged) {
        staged->packets+=state_packets;staged->writes+=state_writes;
        rsx_raster_state_=*staged;
    }
    if(transform) {
        transform->packets+=transform_packets;transform->writes+=transform_writes;
        rsx_transform_state_=*transform;
    }
    if(parameters) {
        parameters->packets+=parameter_packets;parameters->writes+=parameter_writes;
        rsx_shader_parameters_=*parameters;
    }
    if(vertex) {
        vertex->packets+=vertex_packets;vertex->writes+=vertex_writes;
        rsx_vertex_arrays_=*vertex;
    }
    if(fragment) {
        fragment->packets+=fragment_packets;fragment->writes+=fragment_writes;
        rsx_fragment_binding_=*fragment;
    }
    if(surface) {
        surface->packets+=surface_packets;surface->writes+=surface_writes;
        rsx_surface_state_=*surface;
    }
    if(clear) {
        clear->packets+=clear_packets;clear->writes+=clear_writes;clear->clears+=plan_count;
        clear->color_pixels+=color_pixels;clear->depth_pixels+=depth_pixels;rsx_clear_state_=*clear;
    }
    if(primitive) {
        primitive->packets+=primitive_packets;primitive->writes+=primitive_writes;
        primitive->invalidations+=invalidations;rsx_primitive_state_=*primitive;
    }
    if(rsx_draw_prefix_ && point_phase==PointPhase::closed){
        // No allocation: this fixed record is committed only after all
        // private rendering/backing checks and guest A/Z, GET/REF/state.
        // A refusal above cannot touch ordinal or quality. Later exact
        // individual draws never promote an already uncalibrated surface.
        auto& prefix=*rsx_draw_prefix_;
        if(start_second){
            auto& h=*experimental_prefix_flip_;
            h.first_surface_quality=prefix;
            ++h.label_acquires;
            prefix=RsxDrawPrefixState{};
            prefix.reference_mode=RsxPrefixMode::experimental_ideal_smooth;
            prefix.display_buffer_index=1;
        }
        const auto ordinal=prefix.committed;
        const auto quality=prefix_draw->quality;
        prefix.begin[ordinal]=draw_begin_io;prefix.end[ordinal]=next_get;prefix.mode[ordinal]=draw_mode;
        prefix.scope_quality[ordinal]=quality;
        if(quality==uncalibrated){
            prefix.uncalibrated_draw_mask|=1u<<ordinal;
            if(!prefix.first_uncalibrated_ordinal){
                prefix.first_uncalibrated_ordinal=ordinal;
                prefix.first_uncalibrated_begin_io=draw_begin_io;
                prefix.experimental_model=RsxExperimentalModel::ideal_area_integral_smooth_polygon_v1;
            }
            prefix.surface_quality=uncalibrated;
        }else if(!prefix.uncalibrated_draw_mask){
            prefix.surface_quality=verified;++prefix.verified_prefix_draws;
        }
        ++prefix.committed;
    }
    if(queued_flip){
        headless_flip_->pending=queued_flip;++headless_flip_->submitted;
    }
    if(queued_experimental_flip){
        experimental_prefix_flip_->pending=queued_experimental_flip;++experimental_prefix_flip_->submitted;
    }
    if(report_model)rsx_local_report_model_=*report_model;
    if(preserve_model)rsx_xrgb_preserve_storage_model_=*preserve_model;
    if(generic_xrgb_clear)rsx_generic_xrgb_clear_model_=*generic_xrgb_clear;
    if(backend_model)rsx_xrgb_backend_label_model_=*backend_model;
    if(queued_xrgb_readback){
        if(repeatable_target){
            if(xrgb_second){
                auto& epochs=*rsx_xrgb_repeatable_frames_;
                epochs.completed_epochs[rsx_fifo_stats_.publishes-1]=RsxXrgbEpochHistory{*xrgb_first_history,
                    *rsx_xrgb_completion_model_->completed,*rsx_xrgb_poll_sleep_,*rsx_xrgb_logical_timestamp_reads_,*gcm_xrgb_wait_flip_ea_};
                // Reset only per-epoch witnesses after all prior validation and
                // the new complete batch commit. Global counters and history remain.
                rsx_xrgb_completion_model_.emplace();rsx_xrgb_poll_sleep_.emplace();
                rsx_xrgb_logical_timestamp_reads_.emplace();gcm_xrgb_wait_flip_ea_.reset();
            }
            repeatable_target->pending=queued_xrgb_readback;
        }else if(xrgb_second){
            rsx_xrgb_sequential_frames_->first_history=xrgb_first_history;
            rsx_xrgb_sequential_frames_->second.pending=queued_xrgb_readback;
        }else rsx_xrgb_headless_readback_->pending=queued_xrgb_readback;
    }
    rsx_fifo_stats_.nops+=nops;rsx_fifo_stats_.set_refs+=refs;++rsx_fifo_stats_.publishes;
    return true;
}
bool Lv2Process::latch_rsx_xrgb_readback(Memory& m) noexcept {
    const bool second=rsx_xrgb_sequential_frames_ && rsx_xrgb_sequential_frames_->second.pending;
    auto* capture=rsx_xrgb_repeatable_frames_?const_cast<RsxXrgbHeadlessReadback*>(active_xrgb_readback()):
        second?&rsx_xrgb_sequential_frames_->second:rsx_xrgb_headless_readback_?&*rsx_xrgb_headless_readback_:nullptr;
    if(main_memory_!=&m || terminal_ || !capture || !capture->pending ||
       !rsx_context_ || !gcm_first_segment_ || !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
       !display_setup_ || !rsx_surface_state_ || !rsx_surface_state_->complete || !rsx_xrgb_preserve_storage_model_ ||
       !rsx_xrgb_preserve_storage_model_->committed_clear || !rsx_xrgb_preserve_storage_model_->raw_x_uncalibrated ||
       !rsx_local_report_model_ || !rsx_xrgb_backend_label_model_ || !rsx_xrgb_backend_label_model_->committed_release ||
       !m.has_rsx_context() || !m.has_rsx_device() || !m.rsx_local_size())return false;
    auto& h=*capture;
    const auto frame=*h.pending;
    const auto& d=frame.selected.descriptor;
    const auto& s=*rsx_surface_state_;
    const auto& w=*rsx_xrgb_preserve_storage_model_->committed_clear;
    const auto& report=*rsx_local_report_model_;
    const auto& label=*rsx_xrgb_backend_label_model_->committed_release;
    constexpr auto report_base=reports+0x1400;
    const auto local=m.rsx_local_size();
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto depth_span=static_cast<std::uint64_t>(w.depth_pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto color_ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
    const auto depth_ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+w.depth_offset;
    const auto rgb_bytes=static_cast<std::size_t>(d.width)*d.height*3;
    if(h.captured || !h.rgb_pixels.empty() || h.reserved_pixels.size()!=RsxXrgbHeadlessReadback::max_rgb_bytes ||
       !frame.raw_x_uncalibrated || !frame.logical_timing_only || frame.begin_tick!=(rsx_xrgb_repeatable_frames_?3*xrgb_epoch()-2:second?4u:1u) || frame.end_tick!=(rsx_xrgb_repeatable_frames_?3*xrgb_epoch():second?6u:3u) ||
       !d.width || !d.height || d.width>RsxXrgbHeadlessReadback::max_width || d.height>RsxXrgbHeadlessReadback::max_height ||
       rgb_bytes>h.reserved_pixels.size() || d.pitch<d.width*4u || w.depth_pitch<d.width*4u ||
       d.offset>=local || span>local-d.offset || w.depth_offset>=local || depth_span>local-w.depth_offset ||
       m.data_prefix(color_ea,span,false)!=span || m.data_prefix(depth_ea,depth_span,false)!=depth_span ||
       !s.format || (*s.format&0xffffu)!=0x145u || !s.offset[0] || !s.pitch[0] || !s.offset[4] || !s.pitch[4] ||
       *s.offset[0]!=d.offset || *s.pitch[0]!=d.pitch || *s.offset[4]!=w.depth_offset || *s.pitch[4]!=w.depth_pitch ||
       s.width!=d.width || s.height!=d.height || s.color_span!=span || s.depth_span!=depth_span ||
       w.width!=d.width || w.height!=d.height || w.color_offset!=d.offset || w.color_pitch!=d.pitch ||
       w.x || w.y || w.command!=0xf3u || !w.x_storage_unknown || w.rgb_mask!=0xffffffu || w.zmask!=UINT32_MAX ||
       frame.selected.id>=display_setup_->buffers.size() || !display_setup_->buffers[frame.selected.id] ||
       *display_setup_->buffers[frame.selected.id]!=d || frame.guest_get!=frame.guest_put || frame.guest_get!=frame.flip_io+8 ||
       rsx_context_->fifo_get!=frame.guest_get || rsx_context_->fifo_ref!=frame.guest_ref ||
       m.read(put,4)!=frame.guest_put || m.read(get,4)!=frame.guest_get || m.read(ref,4)!=frame.guest_ref ||
       m.read(gcm_first_segment_->context+8,4)!=gcm_first_segment_->io+frame.guest_put ||
       m.read_rsx_io_word(frame.flip_io)!=0x0004feacu || m.read_rsx_io_word(frame.flip_io+4)!=frame.selected.id ||
       report.context_id!=rsx_context_->id || report.committed_events!=frame.end_tick || report.ticks[0]!=frame.begin_tick ||
       report.ticks[1]!=frame.end_tick || m.read(report_base,8)!=frame.begin_tick || m.read(report_base+16,8)!=frame.end_tick ||
       m.read(report_base+8,8)!=0 || m.read(report_base+24,8)!=0 ||
       label.index!=frame.backend_index || label.value!=frame.backend_value || label.index>=256 ||
       m.read(reports+16u*label.index,4)!=label.value)return false;
    // Refuse stale/modified modeled RGB or Z/S instead of reconstructing
    // from the clear witness. X is deliberately not examined for fidelity.
    // The single-threaded guest is suspended between validation and copy.
    for(std::uint32_t y=0;y<d.height;++y)for(std::uint32_t x=0;x<d.width;++x){
        const auto color=color_ea+static_cast<std::uint64_t>(y)*d.pitch+4*x;
        const auto depth=depth_ea+static_cast<std::uint64_t>(y)*w.depth_pitch+4*x;
        if((m.read(color,4)&0xffffffu)!=w.rgb || m.read(depth,4)!=w.zstencil)return false;
    }
    for(std::uint32_t y=0;y<d.height;++y)for(std::uint32_t x=0;x<d.width;++x){
        const auto color=color_ea+static_cast<std::uint64_t>(y)*d.pitch+4*x;
        const auto at=(static_cast<std::size_t>(y)*d.width+x)*3;
        for(unsigned c=0;c<3;++c)h.reserved_pixels[at+c]=static_cast<std::uint8_t>(m.read(color+1+c,1));
    }
    h.reserved_pixels.resize(rgb_bytes); // shrink preallocated storage
    h.rgb_pixels.swap(h.reserved_pixels);h.captured=frame;h.pending.reset();
    // Host capture only. Guest flip DONE, callbacks, IRQs, and clock are untouched.
    return true;
}
bool Lv2Process::latch_headless_flip(Memory& m) noexcept {
    if(main_memory_!=&m || terminal_ || !headless_flip_ || !headless_flip_->pending ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done)return false;
    auto& h=*headless_flip_;
    const auto selected=*h.pending;
    const auto& d=selected.descriptor;
    if(!d.width || !d.height || d.width>64 || d.height>64 || d.pitch<d.width*4)return false;
    const auto base=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height-1)+d.width*4;
    if(d.offset>=m.rsx_local_size() || span>m.rsx_local_size()-d.offset ||
       m.data_prefix(base,span,false)!=span)return false;
    // Read the actual committed guest attachment, not generated test data.
    // Copy active pixels only; no physical monitor or timing is modeled.
    std::array<std::uint8_t,64*64*4> pixels{};
    for(std::uint32_t y=0;y<d.height;++y)
        for(std::uint32_t x=0;x<d.width*4;++x)
            pixels[static_cast<std::size_t>(y)*d.width*4+x]=static_cast<std::uint8_t>(
                m.read(base+static_cast<std::uint64_t>(y)*d.pitch+x,1));
    h.front_pixels=pixels;h.front=selected;h.pending.reset();++h.completed;
    flip_waiting_->done=true;
    return true;
}
bool Lv2Process::latch_experimental_prefix_flip(Memory& m) noexcept {
    if(main_memory_!=&m || terminal_ || !experimental_prefix_flip_ || !experimental_prefix_flip_->pending ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done || !rsx_draw_prefix_ || !display_setup_ ||
       !rsx_surface_state_ || !rsx_surface_state_->complete || !rsx_context_ ||
       !rsx_surface_state_->offset[0] || !rsx_surface_state_->pitch[0] ||
       !m.covers(control,Memory::rsx_context_bytes) || !m.rsx_local_size())return false;
    auto& h=*experimental_prefix_flip_;
    const auto selected=*h.pending;
    const auto& d=selected.selected.descriptor;
    constexpr auto bytes=RsxExperimentalHeadlessFlipState::bytes;
    const auto id=selected.selected.id;
    const bool second=id==1 && h.two_frames;
    const auto expected_offset=second?0x384000u:0u;
    const auto flip_io=second?0x1ab0u:0x154cu;
    if(id>1 || (id==1 && !second) || h.submitted!=id+1 || h.completed!=id || h.reserved_pixels.size()!=bytes ||
       (second?(!h.front || h.front->selected.id!=0 || h.front_pixels.size()!=bytes || h.label_acquires!=1 ||
                h.label_releases!=1 || !h.first_surface_quality):bool(h.front) || !h.front_pixels.empty()) ||
       !display_setup_->buffers[id] || *display_setup_->buffers[id]!=d ||
       selected.quality!=*rsx_draw_prefix_ || selected.quality.surface_quality!=RsxDrawQuality::uncalibrated_ideal_smooth ||
       selected.queue_io!=flip_io || selected.guest_get!=flip_io+8 || selected.guest_put!=flip_io+8 ||
       rsx_context_->fifo_get!=selected.guest_get || rsx_context_->fifo_ref!=selected.guest_ref ||
       m.read(Memory::rsx_context_base+0x40,4)!=selected.guest_put ||
       m.read(Memory::rsx_context_base+0x44,4)!=selected.guest_get ||
       m.read(Memory::rsx_context_base+0x48,4)!=selected.guest_ref ||
       d.offset!=expected_offset || d.pitch!=5120 || d.width!=RsxExperimentalHeadlessFlipState::width || d.height!=RsxExperimentalHeadlessFlipState::height ||
       *rsx_surface_state_->offset[0]!=d.offset || *rsx_surface_state_->pitch[0]!=d.pitch ||
       rsx_surface_state_->width!=d.width || rsx_surface_state_->height!=d.height || rsx_surface_state_->color_span!=bytes)
        return false;
    const auto base=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
    if(d.offset>=m.rsx_local_size() || bytes>m.rsx_local_size()-d.offset || m.data_prefix(base,bytes,false)!=bytes)return false;
    // Actual packed color scanout from backed committed guest memory, not
    // reconstructed samples. All storage preallocated; after validation,
    // copy completes before publishing front descriptor/quality and DONE.
    if(h.two_frames && (!m.covers(reports+0x10,16) || m.data_prefix(reports+0x10,16,true)!=16 ||
       (!second && h.second_pixels.size()!=bytes)))return false;
    for(std::size_t i=0;i<bytes;++i)h.reserved_pixels[i]=static_cast<std::uint8_t>(m.read(base+i,1));
    if(h.two_frames){
        // Flip completion releases the real label at report memory +0x10.
        // Clear all sixteen bytes as observed in the public RSX reference.
        for(unsigned i=0;i<16;i+=4)m.write(reports+0x10+i,4,0);
        ++h.label_releases;
    }
    h.front_pixels.swap(h.reserved_pixels);h.front=selected;h.pending.reset();++h.completed;
    if(h.two_frames && !second)h.reserved_pixels.swap(h.second_pixels);
    flip_waiting_->done=true;
    return true;
}
const RsxXrgbHeadlessReadback* Lv2Process::active_xrgb_readback() const noexcept {
    if(rsx_xrgb_repeatable_frames_ && rsx_fifo_stats_.publishes>1){
        const auto i=rsx_fifo_stats_.publishes-2;
        if(i>=rsx_xrgb_repeatable_frames_->limit-1)return nullptr;
        return &rsx_xrgb_repeatable_frames_->additional[i];
    }
    return rsx_xrgb_headless_readback_?&*rsx_xrgb_headless_readback_:nullptr;
}
RsxXrgbHeadlessReadback* Lv2Process::next_repeatable_readback() noexcept {
    if(!rsx_xrgb_repeatable_frames_ || rsx_fifo_stats_.publishes>=rsx_xrgb_repeatable_frames_->limit)return nullptr;
    if(!rsx_fifo_stats_.publishes)return rsx_xrgb_headless_readback_?&*rsx_xrgb_headless_readback_:nullptr;
    return &rsx_xrgb_repeatable_frames_->additional[rsx_fifo_stats_.publishes-1];
}
bool Lv2Process::ready_xrgb_second_frame(const Memory& m) const noexcept {
    const auto* active=active_xrgb_readback();
    const auto epoch=xrgb_epoch();
    if(rsx_xrgb_repeatable_frames_){
        const auto& model=*rsx_xrgb_repeatable_frames_;
        if(!epoch || epoch>=model.limit || model.completed_epochs[epoch-1] ||
           model.additional[epoch-1].pending || model.additional[epoch-1].captured)return false;
    }else if(!rsx_xrgb_sequential_frames_ || rsx_xrgb_sequential_frames_->first_history ||
       rsx_xrgb_sequential_frames_->second.pending || rsx_xrgb_sequential_frames_->second.captured)return false;
    if(!active || !active->captured || active->pending || !rsx_xrgb_completion_model_ || !rsx_xrgb_completion_model_->completed ||
       !rsx_xrgb_logical_timestamp_reads_ || !rsx_xrgb_logical_timestamp_reads_->counts[0] || !rsx_xrgb_logical_timestamp_reads_->counts[1] ||
       !rsx_xrgb_logical_timestamp_reads_->logical_timing_only || !rsx_xrgb_poll_sleep_ || rsx_xrgb_poll_sleep_->completed!=1 ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done || flip_waiting_->completed_queries!=epoch || flip_waiting_->resets!=epoch+1 ||
       !gcm_xrgb_wait_flip_ea_ || !gcm_first_segment_ || !rsx_context_ || !display_setup_ ||
       !rsx_local_report_model_ || !rsx_xrgb_preserve_storage_model_ || !rsx_xrgb_preserve_storage_model_->committed_clear ||
       !rsx_xrgb_backend_label_model_ || !rsx_xrgb_backend_label_model_->committed_release ||
       !m.has_rsx_context() || !m.has_rsx_device())return false;
    const auto& first=*active->captured;
    const auto& d=first.selected.descriptor;
    const auto& event=*rsx_xrgb_completion_model_->completed;
    const auto& report=*rsx_local_report_model_;
    const auto& store=*rsx_xrgb_preserve_storage_model_;
    const auto& release=*rsx_xrgb_backend_label_model_->committed_release;
    const auto& g=*gcm_first_segment_;
    constexpr auto rb=reports+0x1400;
    if(!first.logical_timing_only || !first.raw_x_uncalibrated || !event.logical_timing_only || !event.raw_x_uncalibrated ||
       event.context_id!=rsx_context_->id || event.guest_put!=first.guest_put || event.flip_io!=first.flip_io ||
       event.buffer_id!=first.selected.id || event.due>clock_us_ || first.selected.id>=display_setup_->buffers.size() ||
       !display_setup_->buffers[first.selected.id] || *display_setup_->buffers[first.selected.id]!=d ||
       first.guest_put!=first.guest_get || rsx_context_->fifo_get!=first.guest_get || rsx_context_->fifo_ref!=first.guest_ref ||
       m.read(get,4)!=first.guest_get || m.read(ref,4)!=first.guest_ref ||
       *gcm_xrgb_wait_flip_ea_!=g.io+first.guest_put || m.read_rsx_io_word(first.guest_put)!=0x00080064 ||
       m.read_rsx_io_word(first.guest_put+4)!=0x10 || m.read_rsx_io_word(first.guest_put+8)!=0 ||
       m.read_rsx_io_word(first.flip_io)!=0x0004feacu || m.read_rsx_io_word(first.flip_io+4)!=first.selected.id ||
       report.context_id!=rsx_context_->id || report.committed_events!=first.end_tick || report.committed_depth_clears!=epoch ||
       report.ticks[0]!=first.begin_tick || report.ticks[1]!=first.end_tick || !store.raw_x_uncalibrated ||
       m.read(rb,8)!=first.begin_tick || m.read(rb+16,8)!=first.end_tick || m.read(rb+8,8)!=0 || m.read(rb+24,8)!=0 ||
       release.index!=first.backend_index || release.value!=first.backend_value || release.index>=256 || release.index==1 ||
       m.read(reports+16u*release.index,4)!=release.value || m.read(reports+0x10,8)!=0 || m.read(reports+0x18,8)!=0)
       return false;
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto ea=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
    const auto& rgb=active->rgb_pixels;
    if(!d.width || !d.height || d.width>RsxXrgbHeadlessReadback::max_width || d.height>RsxXrgbHeadlessReadback::max_height ||
       d.pitch<d.width*4u || m.data_prefix(ea,span,false)!=span || rgb.size()!=static_cast<std::size_t>(d.width)*d.height*3)
        return false;
    for(std::uint32_t y=0;y<d.height;++y)for(std::uint32_t x=0;x<d.width;++x)
        for(unsigned c=0;c<3;++c)if(m.read(ea+static_cast<std::uint64_t>(y)*d.pitch+4*x+1+c,1)!=rgb[(static_cast<std::size_t>(y)*d.width+x)*3+c])return false;
    return true;
}
Stop Lv2Process::gcm_sdk_flip_enqueue_import(Ppu& p,Memory& m) noexcept {
    // Explicit SDK enqueue-only model of s32 gcmSetFlip(context,u8).
    // Unlike the separately modeled reference modern default-context PUT
    // side-effect, this scope leaves publication to the guest's own flush.
    // No implicit callback, rollover, GET advance, label release or flip.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       p.gpr[13]!=Memory::initial_tls_tp || !flip_append_ || !flip_waiting_ ||
       !flip_waiting_->status_known || flip_waiting_->done || !display_setup_ ||
       !gcm_first_segment_ || !rsx_context_ || !rsx_context_->fifo_ready || !m.has_rsx_context() ||
       !m.has_rsx_device())return Stop::model_limit;
    const auto& g=*gcm_first_segment_;
    const auto id=p.gpr[4];
    if(id>255 || p.gpr[3]!=g.context)return Stop::model_limit;
    if(id>7){p.gpr[3]=signed_result(0x802100ffu);return Stop::running;}
    const bool second=flip_append_->commands==xrgb_epoch() && (rsx_xrgb_sequential_frames_ || rsx_xrgb_repeatable_frames_) &&
        ready_xrgb_second_frame(m) && id!=active_xrgb_readback()->captured->selected.id;
    bool indexed_second=false;
    if(gcm_indexed_second_flip_enqueue_enabled_ && id==1 && flip_append_->commands==1 &&
       flip_append_->last_id==0 && rsx_indexed_second_draw_ && rsx_indexed_flip_completion_model_ &&
       rsx_indexed_flip_completion_model_->completed && rsx_indexed_flip_completion_model_->acquired &&
       !rsx_indexed_pending_flip_ && rsx_surface_state_ && rsx_surface_state_->complete &&
       rsx_surface_state_->offset[0] && rsx_surface_state_->pitch[0] && display_setup_->buffers[1] &&
       rsx_indexed_backend_label_model_ && rsx_indexed_backend_label_model_->committed &&
       rsx_indexed_bridge_stats_ && rsx_indexed_bridge_stats_->committed_draws==4 &&
       rsx_font_bridge_stats_ && rsx_font_bridge_stats_->committed_draws==2 &&
       flip_waiting_->resets==2 && flip_waiting_->completed_queries==1 && !flip_waiting_->waiting_queries &&
       !rsx_context_->pending && rsx_fifo_stats_.publishes==4){
        const auto& first=rsx_indexed_flip_completion_model_->completed->submission;
        const auto& acquire=*rsx_indexed_flip_completion_model_->acquired;
        const auto& draw=*rsx_indexed_second_draw_;
        const auto& d=*display_setup_->buffers[1];
        const auto& surface=*rsx_surface_state_;
        const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
        const auto color=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
        indexed_second=first.selected.id==0 && first.context_id==rsx_context_->id &&
            acquire.context_id==rsx_context_->id && acquire.buffer_id==0 && acquire.guest_put==draw.output_get &&
            draw.context_id==rsx_context_->id && draw.output_get==rsx_context_->fifo_get &&
            acquire.guest_ref==rsx_context_->fifo_ref && m.read(get,4)==draw.output_get && m.read(put,4)==draw.output_get &&
            m.read(ref,4)==rsx_context_->fifo_ref && m.read(g.context+8,4)==static_cast<std::uint64_t>(g.io)+draw.output_get+16u &&
            draw.release.index==rsx_indexed_backend_label_model_->owned_index && draw.release.index<256 &&
            draw.release.index!=1 && draw.release.before==first.backend_value &&
            draw.release.before==1u && draw.release.value==2u &&
            m.read(reports+16u*draw.release.index,4)==draw.release.value &&
            m.read(reports+0x10,4)==0 && d.offset!=first.selected.descriptor.offset &&
            d.width && d.height && d.pitch>=d.width*4u && d.offset==*surface.offset[0] &&
            d.pitch==*surface.pitch[0] && d.width==surface.width && d.height==surface.height &&
            span==surface.color_span && m.data_prefix(color,span,false)==span &&
            m.read_rsx_io_word(draw.output_get)==0x00040a74u && m.read_rsx_io_word(draw.output_get+4u)==1u &&
            m.read_rsx_io_word(draw.output_get+8u)==0x00040310u && m.read_rsx_io_word(draw.output_get+12u)==0u;
    }
    if(!display_setup_->buffers[static_cast<std::size_t>(id)] || (flip_append_->commands && !second && !indexed_second) ||
       !m.second_mmapper_rsx_io_backing(g.io,g.io_bytes) || !m.covers(g.context,16))return Stop::model_limit;
    const auto begin=m.read(g.context,4),end=m.read(g.context+4,4),current=m.read(g.context+8,4);
    const auto ctrl_put=m.read(put,4),ctrl_get=m.read(get,4);
    if(begin!=g.io+GcmFirstSegment::first_begin || end!=g.io+GcmFirstSegment::first_end ||
       m.read(g.context+12,4)!=g.callback || current<begin || current>end || end-current<=8 ||
       (current&3) || (ctrl_put&3) || ctrl_put!=ctrl_get || ctrl_put<GcmFirstSegment::first_begin ||
       ctrl_put>current-g.io || !m.covers(current,8) ||
       m.rsx_io_offset(current)!=current-g.io || m.rsx_io_offset(current+4)!=current+4-g.io)
        return Stop::model_limit;
    m.write(current,4,0x0004feacu);m.write(current+4,4,id);
    m.write(g.context+8,4,current+8);
    auto& append=*flip_append_;++append.commands;
    append.last_ea=static_cast<std::uint32_t>(current);append.last_id=static_cast<std::uint32_t>(id);
    p.gpr[3]=0;return Stop::running;
}
bool Lv2Process::valid_xrgb_poll_sleep(const Memory& m,bool completed) const noexcept {
    if(!rsx_xrgb_poll_sleep_ || !active_xrgb_readback() || !active_xrgb_readback()->captured ||
       active_xrgb_readback()->pending || !gcm_xrgb_wait_flip_ea_ || !gcm_first_segment_ ||
       !rsx_context_ || !m.has_rsx_context() || !m.has_rsx_device() || !flip_waiting_ ||
       !flip_waiting_->status_known || flip_waiting_->done!=completed || flip_waiting_->waiting_queries!=xrgb_epoch() ||
       flip_waiting_->completed_queries+1!=xrgb_epoch() || (rsx_xrgb_repeatable_frames_ && flip_waiting_->resets!=xrgb_epoch()) || !rsx_xrgb_backend_label_model_ ||
       !rsx_xrgb_backend_label_model_->committed_release)return false;
    const auto& f=*active_xrgb_readback()->captured;
    const auto& g=*gcm_first_segment_;
    const auto& label=*rsx_xrgb_backend_label_model_->committed_release;
    return f.guest_put==f.guest_get && rsx_context_->fifo_get==f.guest_get && rsx_context_->fifo_ref==f.guest_ref &&
        m.read(put,4)==f.guest_put && m.read(get,4)==f.guest_get && m.read(ref,4)==f.guest_ref &&
        *gcm_xrgb_wait_flip_ea_==static_cast<std::uint64_t>(g.io)+f.guest_put &&
        m.read(g.context+8,4)==static_cast<std::uint64_t>(*gcm_xrgb_wait_flip_ea_)+12 &&
        m.read_rsx_io_word(f.guest_put)==0x00080064u && m.read_rsx_io_word(f.guest_put+4)==0x10u &&
        m.read_rsx_io_word(f.guest_put+8)==0u && label.index<256 && label.index!=1 &&
        label.index==f.backend_index && label.value==f.backend_value && m.read(reports+label.index*16u,4)==label.value &&
        m.data_prefix(reports+0x10,16,false)==16;
}
bool Lv2Process::valid_xrgb_completion_frame(const Memory& m) const noexcept {
    if(!valid_xrgb_poll_sleep(m) || !rsx_surface_state_ || !rsx_surface_state_->complete || !display_setup_ ||
       !rsx_xrgb_preserve_storage_model_ || !rsx_xrgb_preserve_storage_model_->raw_x_uncalibrated ||
       !rsx_xrgb_preserve_storage_model_->committed_clear || !rsx_local_report_model_)return false;
    const auto& h=*active_xrgb_readback();
    const auto& f=*h.captured;
    const auto& d=f.selected.descriptor;
    const auto& c=*rsx_xrgb_preserve_storage_model_->committed_clear;
    const auto& s=*rsx_surface_state_;
    const auto& r=*rsx_local_report_model_;
    const auto local=m.rsx_local_size();
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto zspan=static_cast<std::uint64_t>(c.depth_pitch)*(d.height?d.height-1u:0u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto color=static_cast<std::uint64_t>(Memory::rsx_local_base)+d.offset;
    const auto depth=static_cast<std::uint64_t>(Memory::rsx_local_base)+c.depth_offset;
    constexpr auto rb=reports+0x1400;
    if(!f.logical_timing_only || !f.raw_x_uncalibrated || f.selected.id>=display_setup_->buffers.size() ||
       !display_setup_->buffers[f.selected.id] || *display_setup_->buffers[f.selected.id]!=d ||
       !d.width || !d.height || d.width>RsxXrgbHeadlessReadback::max_width || d.height>RsxXrgbHeadlessReadback::max_height ||
       d.pitch<d.width*4u || c.depth_pitch<d.width*4u || d.offset>=local || span>local-d.offset ||
       c.depth_offset>=local || zspan>local-c.depth_offset || s.color_span!=span || s.depth_span!=zspan ||
       !s.offset[0] || !s.pitch[0] || *s.offset[0]!=d.offset || *s.pitch[0]!=d.pitch ||
       !s.format || (*s.format&0xffffu)!=0x145u || !s.offset[4] || !s.pitch[4] ||
       *s.offset[4]!=c.depth_offset || *s.pitch[4]!=c.depth_pitch || s.width!=d.width || s.height!=d.height ||
       m.read_rsx_io_word(f.flip_io)!=0x0004feacu || m.read_rsx_io_word(f.flip_io+4)!=f.selected.id ||
       m.read(gcm_first_segment_->context+12,4)!=gcm_first_segment_->callback ||
       c.color_offset!=d.offset || c.color_pitch!=d.pitch || c.width!=d.width || c.height!=d.height ||
       !c.x_storage_unknown || c.rgb_mask!=0xffffffu || c.zmask!=UINT32_MAX ||
       m.data_prefix(color,span,false)!=span || m.data_prefix(depth,zspan,false)!=zspan ||
       h.rgb_pixels.size()!=static_cast<std::size_t>(d.width)*d.height*3 ||
       r.context_id!=rsx_context_->id || r.committed_events!=f.end_tick || r.ticks[0]!=f.begin_tick || r.ticks[1]!=f.end_tick ||
       m.read(rb,8)!=f.begin_tick || m.read(rb+16,8)!=f.end_tick || m.read(rb+8,8)!=0 || m.read(rb+24,8)!=0)
        return false;
    for(std::uint32_t y=0;y<d.height;++y)for(std::uint32_t x=0;x<d.width;++x){
        const auto ea=color+static_cast<std::uint64_t>(y)*d.pitch+4*x;
        if((m.read(ea,4)&0xffffffu)!=c.rgb || m.read(depth+static_cast<std::uint64_t>(y)*c.depth_pitch+4*x,4)!=c.zstencil)return false;
        const auto at=(static_cast<std::size_t>(y)*d.width+x)*3;
        for(unsigned k=0;k<3;++k)if(m.read(ea+1+k,1)!=h.rgb_pixels[at+k])return false;
    }
    return true;
}
bool Lv2Process::schedule_rsx_xrgb_completion(Ppu& p,Memory& m,std::uint32_t buffer_id,
    std::uint32_t flip_io,std::uint64_t due) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || !blocked_ || blocked_->cpu.reason!=Stop::timer_wait ||
       !rsx_xrgb_completion_model_ || rsx_xrgb_completion_model_->pending || rsx_xrgb_completion_model_->completed ||
       !rsx_xrgb_poll_sleep_ || !rsx_xrgb_poll_sleep_->pending_pc || p.pc!=*rsx_xrgb_poll_sleep_->pending_pc ||
       p.gpr[3]!=200 || p.gpr[11]!=141 || due<=clock_us_ || due>wake_us_ || !valid_xrgb_completion_frame(m))return false;
    const auto& f=*active_xrgb_readback()->captured;
    if(buffer_id!=f.selected.id || flip_io!=f.flip_io || m.data_prefix(reports+0x10,16,true)!=16)return false;
    for(unsigned i=0;i<4;++i)if(m.read(reports+0x10+4*i,4)!=rsx_xrgb_poll_sleep_->reserved_slot[i])return false;
    rsx_xrgb_completion_model_->pending=RsxXrgbCompletionEvent{rsx_context_->id,buffer_id,flip_io,f.guest_put,due,true,true};
    return true;
}
bool Lv2Process::deliver_rsx_xrgb_completion(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || !blocked_ || blocked_->cpu.reason!=Stop::timer_wait ||
       !rsx_xrgb_completion_model_ || !rsx_xrgb_completion_model_->pending || rsx_xrgb_completion_model_->completed ||
       !rsx_xrgb_poll_sleep_ || !rsx_xrgb_poll_sleep_->pending_pc || p.pc!=*rsx_xrgb_poll_sleep_->pending_pc ||
       p.gpr[3]!=200 || p.gpr[11]!=141 || !valid_xrgb_completion_frame(m))return false;
    auto& model=*rsx_xrgb_completion_model_;
    const auto e=*model.pending;
    const auto& f=*active_xrgb_readback()->captured;
    if(clock_us_!=e.due || clock_us_>wake_us_ || e.context_id!=rsx_context_->id || e.buffer_id!=f.selected.id ||
       e.flip_io!=f.flip_io || e.guest_put!=f.guest_put || !e.logical_timing_only || !e.raw_x_uncalibrated ||
       m.data_prefix(reports+0x10,16,true)!=16)return false;
    for(unsigned i=0;i<4;++i)if(m.read(reports+0x10+4*i,4)!=rsx_xrgb_poll_sleep_->reserved_slot[i])return false;
    // Explicit reference-model event. Device-owned wait slot only; separate
    // CPU sleep remains pending. No PPU callback, IRQ, present or physical time.
    for(unsigned i=0;i<4;++i)m.write(reports+0x10+4*i,4,0);
    flip_waiting_->done=true;model.completed=e;model.pending.reset();
    return true;
}
Stop Lv2Process::gcm_xrgb_logical_timestamp_import(Ppu& p,Memory& m) noexcept {
    // Separate opt-in: read actual BE64 report timer, but values are model
    // partial-order ordinals, not physical nanoseconds. No manufactured time.
    const auto index=p.gpr[3];
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || thread_pair_ || index>=2 ||
       !rsx_xrgb_logical_timestamp_reads_ || !rsx_xrgb_logical_timestamp_reads_->logical_timing_only ||
       !rsx_xrgb_completion_model_ || !rsx_xrgb_completion_model_->completed || rsx_xrgb_completion_model_->pending ||
       !active_xrgb_readback() || !active_xrgb_readback()->captured ||
       !rsx_local_report_model_ || !rsx_context_ || !m.has_rsx_context() || !m.has_rsx_device() ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
       flip_waiting_->completed_queries!=xrgb_epoch() || flip_waiting_->resets!=xrgb_epoch()+1)return Stop::model_limit;
    const auto& frame=*active_xrgb_readback()->captured;
    const auto& event=*rsx_xrgb_completion_model_->completed;
    const auto& report=*rsx_local_report_model_;
    const auto at=reports+0x1400+16*index;
    auto& count=rsx_xrgb_logical_timestamp_reads_->counts[static_cast<std::size_t>(index)];
    if(!frame.raw_x_uncalibrated || !frame.logical_timing_only || !event.raw_x_uncalibrated || !event.logical_timing_only ||
       event.context_id!=rsx_context_->id || event.guest_put!=frame.guest_put || event.buffer_id!=frame.selected.id ||
       event.flip_io!=frame.flip_io || event.due>clock_us_ || report.context_id!=rsx_context_->id ||
       report.committed_events!=frame.end_tick || !report.ticks[index] || m.data_prefix(at,16,false)!=16 ||
       rsx_context_->fifo_get!=frame.guest_get || m.read(put,4)!=frame.guest_put || m.read(get,4)!=frame.guest_get ||
       m.read(ref,4)!=frame.guest_ref || count==UINT64_MAX)return Stop::model_limit;
    const auto live=m.read(at,8);
    if(live!=*report.ticks[index] || live!=(index==0?frame.begin_tick:frame.end_tick) || m.read(at+8,8)!=0)
        return Stop::model_limit;
    p.gpr[3]=live;++count;return Stop::running;
}
Stop Lv2Process::gcm_indexed_wait_flip_enqueue_import(Ppu& p,Memory& m) noexcept {
    // Only the explicit, owned indexed pending submission permits this void SDK append.
    // This does not consume any queue, produce a completion, or modify labels.
    const bool second=gcm_indexed_second_wait_flip_enqueue_enabled_ && rsx_indexed_pending_flip_ &&
        rsx_indexed_pending_flip_->selected.id==1 && rsx_indexed_second_draw_ &&
        rsx_indexed_flip_completion_model_ && rsx_indexed_flip_completion_model_->completed &&
        rsx_indexed_flip_completion_model_->acquired && gcm_indexed_wait_flip_ea_;
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || thread_pair_ ||
       (second?gcm_indexed_second_wait_flip_ea_:gcm_indexed_wait_flip_ea_) || !rsx_indexed_pending_flip_ ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
       flip_waiting_->resets!=(second?2u:1u) || flip_waiting_->completed_queries!=(second?1u:0u) ||
       !flip_append_ || flip_append_->commands!=(second?2u:1u) || !gcm_first_segment_ ||
       !rsx_context_ || !rsx_context_->fifo_ready || rsx_context_->pending ||
       !m.has_rsx_context() || !m.has_rsx_device() || !display_setup_ ||
       !rsx_surface_state_ || !rsx_surface_state_->complete ||
       !rsx_indexed_backend_label_model_ || !rsx_indexed_backend_label_model_->committed ||
       !rsx_idle_barrier_model_ || !rsx_idle_barrier_model_->committed ||
       rsx_fifo_stats_.maps!=1 || rsx_fifo_stats_.resets!=1 || rsx_fifo_stats_.publishes!=(second?5u:3u))
        return Stop::model_limit;
    const auto& g=*gcm_first_segment_;
    const auto& f=*rsx_indexed_pending_flip_;
    const auto& ctx=*rsx_context_;
    const auto& prior=second?*rsx_indexed_second_draw_:*rsx_indexed_backend_label_model_->committed;
    if(second){
        const auto& completed=*rsx_indexed_flip_completion_model_->completed;
        const auto& acquire=*rsx_indexed_flip_completion_model_->acquired;
        if(completed.submission.selected.id!=0 || completed.submission.context_id!=ctx.id ||
           completed.wait_ea!=*gcm_indexed_wait_flip_ea_ || acquire.context_id!=ctx.id ||
           acquire.buffer_id!=0 || acquire.guest_put!=prior.output_get || acquire.guest_ref!=ctx.fifo_ref ||
           prior.release.before!=completed.submission.backend_value || prior.release.before!=1u ||
           prior.release.value!=2u || flip_waiting_->waiting_queries ||
           m.data_prefix(reports+0x10,16,false)!=16 || m.read(reports+0x10,4)!=0 ||
           m.read(reports+0x14,4)!=completed.previous_slot[1] ||
           m.read(reports+0x18,4)!=completed.previous_slot[2] ||
           m.read(reports+0x1c,4)!=completed.previous_slot[3] ||
           m.read_rsx_io_word(acquire.input_get)!=0x00080064u ||
           m.read_rsx_io_word(acquire.input_get+4u)!=0x10u ||
           m.read_rsx_io_word(acquire.input_get+8u)!=0u)
            return Stop::model_limit;
    }
    const auto& d=f.selected.descriptor;
    const auto& surface=*rsx_surface_state_;
    const auto begin=m.read(g.context,4),end=m.read(g.context+4,4),current=m.read(g.context+8,4);
    if(f.context_id!=ctx.id || prior.context_id!=ctx.id || prior.output_get!=f.input_get ||
       f.selected.id>=display_setup_->buffers.size() || !display_setup_->buffers[f.selected.id] ||
       *display_setup_->buffers[f.selected.id]!=d || !surface.offset[0] || !surface.pitch[0] ||
       *surface.offset[0]!=d.offset || *surface.pitch[0]!=d.pitch || surface.width!=d.width || surface.height!=d.height ||
       !f.uncalibrated_render || !f.uncalibrated_reference_init || !f.uncalibrated_dither_quantization ||
       f.backend_index>=256 || f.backend_index==1 || f.backend_index==rsx_idle_barrier_model_->owned_index ||
       f.backend_index!=prior.release.index || f.backend_index!=rsx_indexed_backend_label_model_->owned_index ||
       f.backend_value!=prior.release.value || m.data_prefix(reports+16u*f.backend_index,16,false)!=16 ||
       m.read(reports+16u*f.backend_index,4)!=f.backend_value ||
       p.gpr[3]!=g.context || m.data_prefix(g.context,16,true)!=16 ||
       begin!=g.io+GcmFirstSegment::first_begin || end!=g.io+GcmFirstSegment::first_end ||
       m.read(g.context+12,4)!=g.callback || current<begin || current>end || end-current<12u ||
       (current&3u) || current!=static_cast<std::uint64_t>(g.io)+f.guest_put ||
       f.guest_get!=f.guest_put || f.guest_get!=f.flip_io+8u ||
       ctx.fifo_get!=f.guest_get || ctx.fifo_ref!=f.guest_ref ||
       m.read(put,4)!=f.guest_put || m.read(get,4)!=f.guest_get || m.read(ref,4)!=f.guest_ref ||
       flip_append_->last_ea!=g.io+f.flip_io || flip_append_->last_id!=f.selected.id ||
       m.read_rsx_io_word(f.flip_io)!=0x0004feacu || m.read_rsx_io_word(f.flip_io+4u)!=f.selected.id ||
       !m.second_mmapper_rsx_io_backing(g.io,g.io_bytes) || !m.covers(current,12) ||
       m.rsx_io_offset(current)!=current-g.io || m.rsx_io_offset(current+4u)!=current+4u-g.io ||
       m.rsx_io_offset(current+8u)!=current+8u-g.io)
        return Stop::model_limit;
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height-1u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto local=m.rsx_local_size();
    if(!d.width || !d.height || d.width>1280u || d.height>720u || d.pitch<d.width*4u ||
       d.offset>=local || span>local-d.offset || surface.color_span!=span ||
       m.data_prefix(Memory::rsx_local_base+static_cast<std::uint64_t>(d.offset),span,false)!=span)
        return Stop::model_limit;
    m.write(current,4,0x00080064u); // incrementing count=2 offset/acquire
    m.write(current+4,4,0x10u);     // reserved flip slot1; not released here
    m.write(current+8,4,0u);
    m.write(g.context+8,4,current+12u);
    (second?gcm_indexed_second_wait_flip_ea_:gcm_indexed_wait_flip_ea_)=static_cast<std::uint32_t>(current);
    return Stop::running; // void: all argument registers unchanged
}
bool Lv2Process::valid_rsx_indexed_completion_context(const Memory& m,bool delivered,std::uint32_t published) const noexcept {
    if(!rsx_indexed_flip_completion_model_ || rsx_indexed_flip_completion_model_->acquired ||
       rsx_indexed_flip_completion_model_->completed.has_value()!=delivered ||
       !rsx_indexed_pending_flip_ || !gcm_indexed_wait_flip_ea_ || !gcm_first_segment_ ||
       !rsx_context_ || !rsx_context_->fifo_ready || rsx_context_->pending ||
       !m.has_rsx_context() || !m.has_rsx_device() || !m.covers(control,Memory::rsx_context_bytes) ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done!=delivered ||
       flip_waiting_->resets!=1u || flip_waiting_->waiting_queries || flip_waiting_->completed_queries ||
       !flip_append_ || flip_append_->commands!=1u || !display_setup_ ||
       !rsx_surface_state_ || !rsx_surface_state_->complete || !rsx_surface_state_->metadata_only_xrgb ||
       !rsx_indexed_backend_label_model_ || !rsx_indexed_backend_label_model_->committed ||
       !rsx_idle_barrier_model_ || !rsx_idle_barrier_model_->committed ||
       !rsx_indexed_bridge_stats_ || rsx_indexed_bridge_stats_->committed_draws!=2u || !rsx_indexed_bridge_stats_->uncalibrated ||
       !rsx_font_bridge_stats_ || rsx_font_bridge_stats_->committed_draws!=1u || !rsx_font_bridge_stats_->uncalibrated ||
       !rsx_indexed_metadata_ || !rsx_indexed_metadata_->reference_init || !rsx_raster_state_ ||
       rsx_fifo_stats_.maps!=1 || rsx_fifo_stats_.resets!=1 || rsx_fifo_stats_.publishes!=3)
        return false;
    const auto& f=*rsx_indexed_pending_flip_;
    const auto& g=*gcm_first_segment_;
    const auto& ctx=*rsx_context_;
    const auto& prior=*rsx_indexed_backend_label_model_->committed;
    const auto& surface=*rsx_surface_state_;
    const auto& quality=*rsx_indexed_metadata_->reference_init;
    const auto& d=f.selected.descriptor;
    const auto wait=*gcm_indexed_wait_flip_ea_;
    const auto current=m.read(g.context+8,4);
    if(f.context_id!=ctx.id || prior.context_id!=ctx.id || prior.output_get!=f.input_get ||
       f.selected.id!=0u || !display_setup_->buffers[0] || *display_setup_->buffers[0]!=d ||
       !surface.format || (*surface.format&0xffffu)!=0x145u || !surface.offset[0] || !surface.pitch[0] ||
       *surface.offset[0]!=d.offset || *surface.pitch[0]!=d.pitch || surface.width!=d.width || surface.height!=d.height ||
       !d.width || !d.height || d.width>1280u || d.height>720u || d.pitch<d.width*4u ||
       !f.uncalibrated_render || !f.uncalibrated_reference_init || !f.uncalibrated_dither_quantization ||
       quality.context_id!=ctx.id || !quality.uncalibrated_reference_init || !quality.uncalibrated_dither_quantization ||
       quality.raw[6]!=1u || quality.raw[1]!=0u || rsx_raster_state_->depth_test!=1u ||
       f.backend_index>=256 || f.backend_index==1u || f.backend_index==rsx_idle_barrier_model_->owned_index ||
       f.backend_index!=prior.release.index || f.backend_index!=rsx_indexed_backend_label_model_->owned_index ||
       f.backend_value!=prior.release.value || m.data_prefix(reports+16u*f.backend_index,16,false)!=16 ||
       m.read(reports+16u*f.backend_index,4)!=f.backend_value ||
       m.read(handlers,4)!=0 || m.read(handler_queue,4)!=ctx.queue ||
       m.read(driver+8,4)!=m.rsx_local_size() || m.read(driver+0x50,4)!=ctx.mode ||
       m.data_prefix(g.context,16,false)!=16 || !m.covers(g.callback,16) ||
       m.read(g.context,4)!=g.io+GcmFirstSegment::first_begin || m.read(g.context+4,4)!=g.io+GcmFirstSegment::first_end ||
       m.read(g.context+12,4)!=g.callback || m.read(g.callback,4)!=g.callback+8 || m.read(g.callback+4,4)!=0 ||
       m.read(g.callback+8,4)!=0x44000002u || m.read(g.callback+12,4)!=0x4e800020u ||
       wait!=static_cast<std::uint64_t>(g.io)+f.guest_put || current<static_cast<std::uint64_t>(wait)+12u ||
       current>g.io+GcmFirstSegment::first_end || (current&3u) ||
       f.guest_get!=f.guest_put || f.guest_get!=f.flip_io+8u || f.flip_io!=f.input_get+16u ||
       published<f.guest_put || published>GcmFirstSegment::first_end || (published&3u) ||
       (delivered?current!=static_cast<std::uint64_t>(g.io)+published:published!=f.guest_put || current!=static_cast<std::uint64_t>(wait)+12u) ||
       ctx.fifo_get!=f.guest_get || ctx.fifo_ref!=f.guest_ref ||
       m.read(put,4)!=published || m.read(get,4)!=f.guest_get || m.read(ref,4)!=f.guest_ref || m.data_prefix(get,4,true)!=4 ||
       flip_append_->last_ea!=g.io+f.flip_io || flip_append_->last_id!=f.selected.id ||
       m.read_rsx_io_word(f.input_get)!=0x00040a74u || m.read_rsx_io_word(f.input_get+4u)!=1u ||
       m.read_rsx_io_word(f.input_get+8u)!=0x00040310u || m.read_rsx_io_word(f.input_get+12u)!=0u ||
       m.read_rsx_io_word(f.flip_io)!=0x0004feacu || m.read_rsx_io_word(f.flip_io+4u)!=f.selected.id ||
       m.read_rsx_io_word(f.guest_put)!=0x00080064u || m.read_rsx_io_word(f.guest_put+4u)!=0x10u || m.read_rsx_io_word(f.guest_put+8u)!=0u ||
       !m.second_mmapper_rsx_io_backing(g.io,g.io_bytes) || !m.covers(wait,12u) ||
       m.rsx_io_offset(wait)!=f.guest_put || m.rsx_io_offset(wait+4u)!=f.guest_put+4u || m.rsx_io_offset(wait+8u)!=f.guest_put+8u ||
       m.data_prefix(reports+0x10u,16,true)!=16)
        return false;
    const auto span=static_cast<std::uint64_t>(d.pitch)*(d.height-1u)+static_cast<std::uint64_t>(d.width)*4u;
    const auto local=m.rsx_local_size();
    if(d.offset>=local || span>local-d.offset || surface.color_span!=span ||
       m.data_prefix(Memory::rsx_local_base+static_cast<std::uint64_t>(d.offset),span,false)!=span)return false;
    constexpr std::array<std::uint32_t,4> marker{0x1337c0d3u,0x1337babeu,0x1337beefu,0x1337f001u};
    for(unsigned i=0;i<marker.size();++i)if(m.read(reports+0x10u+4u*i,4)!=(delivered&&i==0?0u:marker[i]))return false;
    if(delivered){
        const auto& e=*rsx_indexed_flip_completion_model_->completed;
        const auto& s=e.submission;
        if(!e.logical_only || e.wait_ea!=wait || e.previous_slot!=marker || s.context_id!=f.context_id ||
           s.input_get!=f.input_get || s.flip_io!=f.flip_io || s.guest_put!=f.guest_put || s.guest_get!=f.guest_get || s.guest_ref!=f.guest_ref ||
           s.selected.id!=f.selected.id || s.selected.descriptor!=d || s.backend_index!=f.backend_index || s.backend_value!=f.backend_value ||
           !s.uncalibrated_render || !s.uncalibrated_reference_init || !s.uncalibrated_dither_quantization)return false;
    }
    return true;
}
bool Lv2Process::deliver_rsx_indexed_completion(Ppu& p,Memory& m,std::uint32_t context_id,
    std::uint32_t buffer_id,std::uint32_t flip_io) noexcept {
    // One explicit logical completion at the host-selected instruction
    // boundary after the wait append. No clock change, scheduled delay,
    // callback, interrupt, scanout, host presentation or readback.
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || blocked_ || thread_pair_ ||
       !rsx_indexed_pending_flip_ || !valid_rsx_indexed_completion_context(m,false,rsx_indexed_pending_flip_->guest_put))return false;
    const auto& f=*rsx_indexed_pending_flip_;
    if(context_id!=f.context_id || buffer_id!=f.selected.id || flip_io!=f.flip_io)return false;
    RsxIndexedFlipCompletion e{f,*gcm_indexed_wait_flip_ea_,{}};
    for(unsigned i=0;i<e.previous_slot.size();++i)e.previous_slot[i]=static_cast<std::uint32_t>(m.read(reports+0x10u+4u*i,4));
    // Only the equality word actually used by the wait packet is released;
    // the three adjacent marker words and all other labels remain unchanged.
    m.write(reports+0x10u,4,0u);
    flip_waiting_->done=true;
    rsx_indexed_flip_completion_model_->completed=e;
    return true;
}
bool Lv2Process::valid_rsx_indexed_second_completion_context(const Memory& m,bool delivered,std::uint32_t published) const noexcept {
    // Separate bounded logical status model; never relax the previous
    // marker-to-zero completion, and never permit equality alone to count
    // as a new event. Preserve all first generation witnesses unchanged.
    if(!rsx_indexed_second_completion_enabled_ || rsx_indexed_second_completion_.has_value()!=delivered || rsx_indexed_second_acquire_ ||
       !rsx_indexed_pending_flip_ || !gcm_indexed_second_wait_flip_ea_ || !gcm_indexed_wait_flip_ea_ ||
       !rsx_indexed_second_draw_ || !rsx_indexed_flip_completion_model_ ||
       !rsx_indexed_flip_completion_model_->completed || !rsx_indexed_flip_completion_model_->acquired ||
       !gcm_first_segment_ || !rsx_context_ || !rsx_context_->fifo_ready || rsx_context_->pending ||
       !m.has_rsx_context() || !m.has_rsx_device() || !m.covers(control,Memory::rsx_context_bytes) ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done!=delivered ||
       flip_waiting_->resets!=2u || flip_waiting_->waiting_queries || flip_waiting_->completed_queries!=1u ||
       !flip_append_ || flip_append_->commands!=2u || !display_setup_ || !display_setup_->buffers[0] || !display_setup_->buffers[1] ||
       !rsx_surface_state_ || !rsx_surface_state_->complete || !rsx_surface_state_->metadata_only_xrgb ||
       !rsx_indexed_backend_label_model_ || !rsx_indexed_backend_label_model_->committed ||
       !rsx_idle_barrier_model_ || !rsx_idle_barrier_model_->committed ||
       !rsx_indexed_bridge_stats_ || rsx_indexed_bridge_stats_->committed_draws!=4u || !rsx_indexed_bridge_stats_->uncalibrated ||
       !rsx_font_bridge_stats_ || rsx_font_bridge_stats_->committed_draws!=2u || !rsx_font_bridge_stats_->uncalibrated ||
       !rsx_indexed_metadata_ || !rsx_indexed_metadata_->reference_init || !rsx_raster_state_ ||
       rsx_fifo_stats_.maps!=1u || rsx_fifo_stats_.resets!=1u || rsx_fifo_stats_.publishes!=5u)
        return false;
    const auto& g=*gcm_first_segment_;
    const auto& ctx=*rsx_context_;
    const auto& history=*rsx_indexed_flip_completion_model_->completed;
    const auto& first=history.submission;
    const auto& acquire=*rsx_indexed_flip_completion_model_->acquired;
    const auto& initial=*rsx_indexed_backend_label_model_->committed;
    const auto& draw=*rsx_indexed_second_draw_;
    const auto& f=*rsx_indexed_pending_flip_;
    const auto& surface=*rsx_surface_state_;
    const auto& quality=*rsx_indexed_metadata_->reference_init;
    const auto& d0=first.selected.descriptor;
    const auto& d1=f.selected.descriptor;
    const auto wait=*gcm_indexed_second_wait_flip_ea_;
    const auto local=m.rsx_local_size();
    const auto io_base=static_cast<std::uint64_t>(g.io);
    constexpr std::array<std::uint32_t,4> marker{0x1337c0d3u,0x1337babeu,0x1337beefu,0x1337f001u};
    if(first.context_id!=ctx.id || f.context_id!=ctx.id || initial.context_id!=ctx.id || draw.context_id!=ctx.id ||
       acquire.context_id!=ctx.id || first.selected.id!=0u || f.selected.id!=1u || acquire.buffer_id!=0u ||
       *display_setup_->buffers[0]!=d0 || *display_setup_->buffers[1]!=d1 || !history.logical_only || history.previous_slot!=marker ||
       !first.uncalibrated_render || !first.uncalibrated_reference_init || !first.uncalibrated_dither_quantization ||
       !f.uncalibrated_render || !f.uncalibrated_reference_init || !f.uncalibrated_dither_quantization ||
       quality.context_id!=ctx.id || !quality.uncalibrated_reference_init || !quality.uncalibrated_dither_quantization ||
       quality.raw[6]!=1u || quality.raw[1]!=0u || rsx_raster_state_->depth_test!=1u ||
       first.guest_ref!=ctx.fifo_ref || acquire.guest_ref!=ctx.fifo_ref || f.guest_ref!=ctx.fifo_ref ||
       rsx_idle_barrier_model_->committed->guest_ref!=ctx.fifo_ref ||
       initial.output_get!=first.input_get || acquire.input_get!=first.guest_put || acquire.output_get!=acquire.input_get+12u ||
       draw.input_get!=acquire.input_get || draw.output_get!=acquire.guest_put || draw.output_get!=f.input_get ||
       history.wait_ea!=*gcm_indexed_wait_flip_ea_ || history.wait_ea!=io_base+first.guest_put ||
       f.backend_index>=256u || f.backend_index==1u || f.backend_index==rsx_idle_barrier_model_->owned_index ||
       f.backend_index!=rsx_indexed_backend_label_model_->owned_index || first.backend_index!=f.backend_index ||
       initial.release.index!=f.backend_index || draw.release.index!=f.backend_index ||
       initial.release.before!=0u || initial.release.value!=1u || first.backend_value!=1u ||
       draw.release.before!=first.backend_value || draw.release.value!=2u || f.backend_value!=2u ||
       initial.release.encoded!=0x10000u || draw.release.encoded!=0x20000u ||
       m.data_prefix(reports+16u*f.backend_index,16,false)!=16u || m.read(reports+16u*f.backend_index,4)!=f.backend_value ||
       m.data_prefix(reports+0x10u,16,false)!=16u || m.read(reports+0x10u,4)!=0u ||
       m.read(reports+0x14u,4)!=marker[1] || m.read(reports+0x18u,4)!=marker[2] || m.read(reports+0x1cu,4)!=marker[3] ||
       m.read(handlers,4)!=0 || m.read(handler_queue,4)!=ctx.queue ||
       m.read(driver+8,4)!=local || m.read(driver+0x50,4)!=ctx.mode ||
       m.data_prefix(g.context,16,false)!=16u || !m.covers(g.callback,16) ||
       m.read(g.context,4)!=io_base+GcmFirstSegment::first_begin || m.read(g.context+4,4)!=io_base+GcmFirstSegment::first_end ||
       m.read(g.context+12,4)!=g.callback || m.read(g.callback,4)!=g.callback+8u || m.read(g.callback+4,4)!=0 ||
       m.read(g.callback+8,4)!=0x44000002u || m.read(g.callback+12,4)!=0x4e800020u ||
       wait!=io_base+f.guest_put ||
       m.read(g.context+8,4)!=(delivered?io_base+published:static_cast<std::uint64_t>(wait)+12u) ||
       ctx.fifo_get!=f.guest_get || m.read(put,4)!=(delivered?published:f.guest_put) || m.read(get,4)!=f.guest_get || m.read(ref,4)!=f.guest_ref ||
       flip_append_->last_ea!=io_base+f.flip_io || flip_append_->last_id!=f.selected.id ||
       !m.second_mmapper_rsx_io_backing(g.io,g.io_bytes))return false;
    const auto range=[&](std::uint32_t at,std::uint32_t len){
        return at>=GcmFirstSegment::first_begin && at<=GcmFirstSegment::first_end && !(at&3u) && len>=4u &&
            len<=GcmFirstSegment::first_end-at && m.covers(io_base+at,len) &&
            m.rsx_io_offset(io_base+at)==at && m.rsx_io_offset(io_base+at+len-4u)==at+len-4u;
    };
    if(delivered){
        const auto& event=*rsx_indexed_second_completion_;
        const auto& rec=event.submission;
        const std::array<std::uint32_t,4> previous{0u,marker[1],marker[2],marker[3]};
        if(!event.logical_only || event.wait_ea!=wait || event.previous_slot!=previous ||
           rec.context_id!=f.context_id || rec.input_get!=f.input_get || rec.flip_io!=f.flip_io || rec.guest_put!=f.guest_put ||
           rec.guest_get!=f.guest_get || rec.guest_ref!=f.guest_ref || rec.selected.id!=f.selected.id || rec.selected.descriptor!=d1 ||
           rec.backend_index!=f.backend_index || rec.backend_value!=f.backend_value ||
           !rec.uncalibrated_render || !rec.uncalibrated_reference_init || !rec.uncalibrated_dither_quantization ||
           published<f.guest_put || published-f.guest_put!=777u*4u || !range(f.guest_put,published-f.guest_put))return false;
    }
    const auto flip=[&](const RsxIndexedPendingFlip& rec){
        return range(rec.input_get,36u) && rec.flip_io==rec.input_get+16u && rec.guest_get==rec.input_get+24u &&
            rec.guest_put==rec.guest_get && m.read_rsx_io_word(rec.input_get)==0x00040a74u && m.read_rsx_io_word(rec.input_get+4u)==1u &&
            m.read_rsx_io_word(rec.input_get+8u)==0x00040310u && m.read_rsx_io_word(rec.input_get+12u)==0u &&
            m.read_rsx_io_word(rec.flip_io)==0x0004feacu && m.read_rsx_io_word(rec.flip_io+4u)==rec.selected.id &&
            m.read_rsx_io_word(rec.guest_put)==0x00080064u && m.read_rsx_io_word(rec.guest_put+4u)==0x10u &&
            m.read_rsx_io_word(rec.guest_put+8u)==0u;
    };
    const auto label=[&](const RsxIndexedBackendLabelWitness& rec){
        return range(rec.tail_io,48u) && rec.output_get==rec.tail_io+48u && rec.invalidations==4u &&
            m.read_rsx_io_word(rec.tail_io+32u)==0x00041d6cu && m.read_rsx_io_word(rec.tail_io+36u)==16u*rec.release.index &&
            m.read_rsx_io_word(rec.tail_io+40u)==0x00041d70u && m.read_rsx_io_word(rec.tail_io+44u)==rec.release.encoded;
    };
    if(!flip(first) || !flip(f) || !label(initial) || !label(draw) ||
       !surface.format || (*surface.format&0xffffu)!=0x145u || !surface.offset[0] || !surface.pitch[0] ||
       !surface.offset[4] || !surface.pitch[4] || *surface.offset[0]!=d1.offset || *surface.pitch[0]!=d1.pitch ||
       d1.width!=surface.width || d1.height!=surface.height || d0.width!=d1.width || d0.height!=d1.height || d0.pitch!=d1.pitch)
        return false;
    const auto span=[&](std::uint32_t pitch){return static_cast<std::uint64_t>(pitch)*(d1.height?d1.height-1u:0u)+static_cast<std::uint64_t>(d1.width)*4u;};
    if(!d1.width || !d1.height || d1.width>1280u || d1.height>720u || d1.pitch<d1.width*4u || *surface.pitch[4]<d1.width*4u)return false;
    const auto colorspan=span(d1.pitch),zspan=span(*surface.pitch[4]);
    const auto backing=[&](std::uint32_t off,std::uint64_t len){return off<local && len<=local-off && m.data_prefix(Memory::rsx_local_base+static_cast<std::uint64_t>(off),len,false)==len;};
    const auto disjoint=[](std::uint32_t a,std::uint64_t an,std::uint32_t b,std::uint64_t bn){return static_cast<std::uint64_t>(a)+an<=b || static_cast<std::uint64_t>(b)+bn<=a;};
    return colorspan==surface.color_span && zspan==surface.depth_span &&
        backing(d0.offset,colorspan) && backing(d1.offset,colorspan) && backing(*surface.offset[4],zspan) &&
        disjoint(d0.offset,colorspan,d1.offset,colorspan) && disjoint(d0.offset,colorspan,*surface.offset[4],zspan) &&
        disjoint(d1.offset,colorspan,*surface.offset[4],zspan);
}
bool Lv2Process::deliver_rsx_indexed_second_completion(Ppu& p,Memory& m,std::uint32_t context_id,
    std::uint32_t buffer_id,std::uint32_t flip_io) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || blocked_ || thread_pair_ ||
       !valid_rsx_indexed_second_completion_context(m))return false;
    const auto& f=*rsx_indexed_pending_flip_;
    if(context_id!=f.context_id || buffer_id!=f.selected.id || flip_io!=f.flip_io)return false;
    RsxIndexedFlipCompletion event{f,*gcm_indexed_second_wait_flip_ea_,{}};
    for(unsigned i=0;i<event.previous_slot.size();++i)event.previous_slot[i]=static_cast<std::uint32_t>(m.read(reports+0x10u+4u*i,4));
    // The old equality word is already zero. No memory write, no new
    // semaphore value, no acquire, no timing, no IRQ or present. Only a
    // caller-selected, separately recorded logical DONE status.
    rsx_indexed_second_completion_=event;
    flip_waiting_->done=true;
    return true;
}
Stop Lv2Process::gcm_xrgb_wait_flip_enqueue_import(Ppu& p,Memory& m) noexcept {
    // Explicit reference-model void enqueue of contiguous offset/acquire
    // registers. Strict/default and other profiles still refuse this import.
    // No implicit service, reserved label write, status transition, callback,
    // rollover, PPU block, or publication.
    if(main_cpu_!=&p || main_memory_!=&m || terminal_ || thread_pair_ ||
       gcm_xrgb_wait_flip_ea_ || !active_xrgb_readback() ||
       !active_xrgb_readback()->captured || active_xrgb_readback()->pending ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done ||
       !flip_append_ || flip_append_->commands!=xrgb_epoch() || !gcm_first_segment_ ||
       !rsx_context_ || !rsx_context_->fifo_ready || !m.has_rsx_context() || !m.has_rsx_device())
        return Stop::model_limit;
    const auto& g=*gcm_first_segment_;
    const auto& frame=*active_xrgb_readback()->captured;
    const auto begin=m.read(g.context,4),end=m.read(g.context+4,4),current=m.read(g.context+8,4);
    if(p.gpr[3]!=g.context || m.data_prefix(g.context,16,true)!=16 ||
       begin!=g.io+GcmFirstSegment::first_begin || end!=g.io+GcmFirstSegment::first_end ||
       m.read(g.context+12,4)!=g.callback || current<begin || current>end || end-current<12u ||
       (current&3u) || current!=static_cast<std::uint64_t>(g.io)+frame.guest_put ||
       frame.guest_get!=frame.guest_put || frame.guest_get!=frame.flip_io+8 ||
       rsx_context_->fifo_get!=frame.guest_get || rsx_context_->fifo_ref!=frame.guest_ref ||
       m.read(put,4)!=frame.guest_put || m.read(get,4)!=frame.guest_get || m.read(ref,4)!=frame.guest_ref ||
       flip_append_->last_ea!=g.io+frame.flip_io || flip_append_->last_id!=frame.selected.id ||
       m.read_rsx_io_word(frame.flip_io)!=0x0004feacu || m.read_rsx_io_word(frame.flip_io+4)!=frame.selected.id ||
       (m.data_prefix(current,12,true)!=12 &&
        !(m.second_mmapper_rsx_io_backing(g.io,g.io_bytes) && m.covers(current,12))) ||
       m.rsx_io_offset(current)!=current-g.io ||
       m.rsx_io_offset(current+4)!=current+4-g.io || m.rsx_io_offset(current+8)!=current+8-g.io)
        return Stop::model_limit;
    m.write(current,4,0x00080064u); // incrementing count=2, offset/acquire
    m.write(current+4,4,0x10u);     // reserved flip slot1 (not released here)
    m.write(current+8,4,0u);
    m.write(g.context+8,4,current+12);
    gcm_xrgb_wait_flip_ea_=static_cast<std::uint32_t>(current);
    return Stop::running; // void: all argument registers unchanged
}
Stop Lv2Process::flip_append_import(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !flip_append_ ||
       !flip_waiting_ || !flip_waiting_->status_known || flip_waiting_->done || !display_setup_ ||
       !gcm_first_segment_ || !rsx_context_ || !service_rsx_context(m))return Stop::model_limit;
    const auto& g=*gcm_first_segment_;
    const auto id=static_cast<std::uint32_t>(p.gpr[4]);
    if((rsx_xrgb_sequential_frames_ || rsx_xrgb_repeatable_frames_) && flip_append_->commands &&
       (flip_append_->commands!=xrgb_epoch() || !ready_xrgb_second_frame(m) || id==active_xrgb_readback()->captured->selected.id))return Stop::model_limit;
    if(p.gpr[3]!=g.context || id>=display_setup_->buffers.size() ||
       !display_setup_->buffers[id])return Stop::model_limit;
    const auto current=m.read(g.context+8,4),end=m.read(g.context+4,4);
    // Old void export only appends two words. No rollover callback, PUT
    // update, command execution or flip completion. The exclusive reserved
    // segment-end convention is the same as first-segment admission.
    if(current>end || end-current<8 || (current&3) ||
       m.data_prefix(current,8,true)!=8 ||
       m.rsx_io_offset(current)!=current-g.io ||
       m.rsx_io_offset(current+4)!=current+4-g.io)return Stop::model_limit;
    m.write(current,4,0x0004feacu);m.write(current+4,4,id);
    m.write(g.context+8,4,current+8);
    auto& append=*flip_append_;++append.commands;
    append.last_ea=static_cast<std::uint32_t>(current);append.last_id=id;
    return Stop::running; // void: preserve r3
}
Stop Lv2Process::flip_waiting_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !flip_waiting_ ||
       !gcm_first_segment_ || !rsx_context_ || !service_rsx_context(m))return Stop::model_limit;
    auto& flip=*flip_waiting_;
    if(nid==0xb2e761d4) {
        // Void export: reset marks waiting, not completion nor even submission.
        if(rsx_indexed_pending_flip_ || (headless_flip_ && headless_flip_->pending) || (experimental_prefix_flip_ && experimental_prefix_flip_->pending))return Stop::model_limit;
        flip.status_known=true;flip.done=false;++flip.resets;return Stop::running;
    }
    if(nid==0x72a577ce){
        if(!flip.status_known)return Stop::model_limit;
        if(flip.done){++flip.completed_queries;p.gpr[3]=0;}
        else{++flip.waiting_queries;p.gpr[3]=1;}
        return Stop::running;
    }
    return Stop::unhandled_import;
}
Stop Lv2Process::sysutil_poll_import(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !sysutil_pending_)return Stop::model_limit;
    auto& queue=*sysutil_pending_;
    // This profile has real queue state but no descriptor dispatcher yet.
    // Pending commands must not be dropped or acknowledged. Empty polling
    // is a real observation of state, not a fabricated callback.
    if(!queue.queued().empty()){++queue.blocked_polls;return Stop::model_limit;}
    ++queue.empty_polls;p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::sysutil_registry_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !sysutil_registry_)return Stop::model_limit;
    auto& registry=*sysutil_registry_;
    const auto slot=static_cast<std::uint32_t>(p.gpr[3]);
    if(slot>=registry.slots.size()){p.gpr[3]=signed_result(0x8002b102u);return Stop::running;}
    if(nid==0x9d98afa0) {
        const auto desc=p.gpr[4],userdata=p.gpr[5];
        // Real callback registration only: a valid 32-bit ELFv1 descriptor
        // and opaque userdata, no invocation or synthetic system event.
        if(!desc || desc>UINT32_MAX || userdata>UINT32_MAX)return Stop::model_limit;
        if((desc&3) || m.data_prefix(desc,8,false)!=8)return Stop::memory;
        const auto entry=m.read(desc,4),toc=m.read(desc+4,4);
        if(!imports_.callback_target(entry) || (toc&3))return Stop::model_limit;
        registry.slots[slot]=SysutilCallbackRegistration{static_cast<std::uint32_t>(desc),static_cast<std::uint32_t>(userdata)};
        ++registry.registrations;p.gpr[3]=0;return Stop::running;
    }
    if(nid==0x02ff3c1b){
        registry.slots[slot].reset();++registry.unregistrations;p.gpr[3]=0;return Stop::running;
    }
    return Stop::unhandled_import;
}
Stop Lv2Process::display_setup_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !display_setup_ ||
       !gcm_first_segment_ || !rsx_context_ || !service_rsx_context(m))return Stop::model_limit;
    auto& setup=*display_setup_;
    if(rsx_indexed_pending_flip_ || (headless_flip_ && headless_flip_->pending) || (experimental_prefix_flip_ && experimental_prefix_flip_->pending))return Stop::model_limit;
    if(nid==0x4ae8d215) {
        const auto mode=static_cast<std::uint32_t>(p.gpr[3]);
        if(mode<1 || mode>3)return Stop::model_limit;
        // Void export: preserve r3; only retain a scheduling preference.
        setup.requested_flip_mode=mode;++setup.mode_requests;return Stop::running;
    }
    if(nid==0xa53d12ae) {
        // Repeatable diagnostics own the initial registered display set.
        // Do not permit a guest to rebind an archived/active buffer midway.
        if(rsx_xrgb_repeatable_frames_ && rsx_fifo_stats_.publishes)return Stop::model_limit;
        const auto id=static_cast<std::uint8_t>(p.gpr[3]);
        if(id>7){p.gpr[3]=signed_result(0x802100ffu);return Stop::running;}
        const auto offset=static_cast<std::uint32_t>(p.gpr[4]);
        const auto pitch=static_cast<std::uint32_t>(p.gpr[5]);
        const auto width=static_cast<std::uint32_t>(p.gpr[6]);
        const auto height=static_cast<std::uint32_t>(p.gpr[7]);
        // This profile supports packed 32-bit local-memory display buffers only.
        // Validate the entire pitched region, overflow-free, before updating.
        if(!width || !height || width>4096 || height>4096 || (offset&3) || (pitch&3) ||
           pitch<static_cast<std::uint64_t>(width)*4 || pitch>16384 ||
           offset>=m.rsx_local_size() ||
           static_cast<std::uint64_t>(pitch)*height>m.rsx_local_size()-offset)
            return Stop::model_limit;
        setup.buffers[id]=DisplayBufferDescriptor{offset,pitch,width,height};
        ++setup.buffer_updates;p.gpr[3]=0;return Stop::running;
    }
    return Stop::unhandled_import;
}
Stop Lv2Process::virtual_video_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || !virtual_video_)return Stop::model_limit;
    auto& video=*virtual_video_;
    constexpr std::uint32_t illegal_parameter=0x8002b222u,device_not_found=0x8002b224u,
        parameter_range=0x8002b223u,unsupported_mode=0x8002b226u,illegal_configuration=0x8002b221u;
    const auto writable=[&](std::uint64_t out,std::uint64_t n,unsigned alignment){
        return !(out%alignment) && m.data_prefix(out,n,true)==n &&
               !(out<Memory::rsx_context_base+Memory::rsx_context_bytes && Memory::rsx_device_base<out+n);
    };
    if(nid==0xa322db75) {
        // Primary reference returns a boolean for current declared
        // resolution and matching aspect (or AUTO). Only known 2D
        // enumeration, zero option and declared outputs are admitted.
        if(!virtual_video_availability_enabled_ || p.gpr[3]>1 || p.gpr[5]>2 || p.gpr[6] ||
           video.availability_queries==UINT64_MAX)return Stop::model_limit;
        const auto id=p.gpr[4];
        if(id!=1 && id!=2 && id!=4 && id!=5 && (id<10 || id>13))return Stop::model_limit;
        const bool available=p.gpr[3]==0 && id==video.resolution &&
            (!p.gpr[5] || p.gpr[5]==video.aspect);
        ++video.availability_queries;
        p.gpr[3]=available?1u:0u;return Stop::running;
    }
    if(nid==0x887572d5) {
        const auto out=p.gpr[5];
        if(!out){p.gpr[3]=signed_result(illegal_parameter);return Stop::running;}
        // One virtual primary output with one device, no secondary output.
        if(static_cast<std::uint32_t>(p.gpr[3])!=0 || static_cast<std::uint32_t>(p.gpr[4])!=0){
            p.gpr[3]=signed_result(device_not_found);return Stop::running;
        }
        // Complete 16-byte output validated before fields change. State ABI
        // has two-byte alignment; preserve reserved bytes in the primary state.
        if(!writable(out,16,2))return Stop::memory;
        // Reference Cell SDK convention: output state enabled = 0, RGB=1.
        // PSL1GHT's VIDEO_STATE_* constants differ; this narrow profile does
        // not claim to have measured a physical console/display.
        m.write(out,1,0);m.write(out+1,1,1);
        m.write(out+8,1,video.resolution);m.write(out+9,1,video.scan);
        m.write(out+10,1,video.conversion);m.write(out+11,1,video.aspect);
        m.write(out+14,2,video.refresh);
        ++video.state_queries;p.gpr[3]=0;return Stop::running;
    }
    const auto conf=p.gpr[4],option=p.gpr[5];
    if(!conf){p.gpr[3]=signed_result(illegal_parameter);return Stop::running;}
    // Bounded virtual mode metadata only: no secondary output, option
    // semantics, blocking mode-change event or vblank.
    if(static_cast<std::uint32_t>(p.gpr[3])!=0)return Stop::model_limit;
    if(nid==0x0bae8772) {
        if(option || p.gpr[6])return Stop::model_limit;
        if((conf&3) || m.data_prefix(conf,16,false)!=16)return Stop::memory;
        const auto pitch=static_cast<std::uint32_t>(m.read(conf+12,4));
        const auto resolution=static_cast<std::uint8_t>(m.read(conf,1));
        const auto format=static_cast<std::uint8_t>(m.read(conf+1,1));
        const auto aspect=static_cast<std::uint8_t>(m.read(conf+2,1));
        if(!pitch){p.gpr[3]=signed_result(parameter_range);return Stop::running;}
        if(resolution==0x92 || resolution==0xa1){p.gpr[3]=signed_result(illegal_configuration);return Stop::running;}
        if(resolution!=1 && resolution!=2){p.gpr[3]=signed_result(unsupported_mode);return Stop::running;}
        const std::uint32_t width=resolution==1?1920u:1280u;
        // Known packed 32-bit RGB formats, normal aspect values and safe
        // pitch only; unsupported physical-mode semantics aren't guessed.
        if(format>1 || aspect>2 || (pitch&3) || pitch<width*4 || pitch>16384)return Stop::model_limit;
        video.resolution=resolution;video.format=format;video.aspect=aspect?aspect:2;
        video.pitch=pitch;video.scan=1;video.conversion=0;
        ++video.configurations;p.gpr[3]=0;return Stop::running;
    }
    if(nid==0x15b0b0cd){
        // Reference get-configuration clears reserved fields and optional
        // option. Validate both output ranges before committing either.
        if(!writable(conf,16,4) || (option && (!writable(option,4,4) ||
            (option<conf+16 && conf<option+4))))return Stop::memory;
        m.clear(conf,16);m.write(conf,1,video.resolution);m.write(conf+1,1,video.format);
        m.write(conf+2,1,video.aspect);m.write(conf+12,4,video.pitch);
        if(option)m.write(option,4,0);
        ++video.config_queries;p.gpr[3]=0;return Stop::running;
    }
    return Stop::unhandled_import;
}
namespace {
std::uint32_t tiled_pitch(std::uint32_t size) noexcept {
    constexpr std::array<std::uint32_t,33> pitches{
        0,512,768,1024,1280,1536,1792,2048,2560,3072,3328,3584,
        4096,5120,6144,6656,7168,8192,10240,12288,13312,14336,
        16384,20480,24576,26624,28672,32768,40960,49152,53248,57344,65536};
    const auto it=std::lower_bound(pitches.begin(),pitches.end(),size);
    return it==pitches.end()?0:*it;
}
}
Stop Lv2Process::gcm_flip_handler_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI is void(vm::ptr<void(u32)>). Record the real guest
    // descriptor, not a native pointer, with no synthetic flip delivery.
    if(!gcm_flip_handler_ || !gcm_depth_tile_metadata_enabled_ || rsx_raster_state_ ||
       main_cpu_!=&p || main_memory_!=&m || !gcm_first_segment_ || !rsx_context_ ||
       !m.has_rsx_context())return Stop::model_limit;
    auto& state=*gcm_flip_handler_;
    const auto desc=p.gpr[3];
    if(desc==0){
        if(state.unregistrations==UINT64_MAX)return Stop::model_limit;
        state.handler.reset();++state.unregistrations;return Stop::running;
    }
    if(desc>UINT32_MAX-7 || state.registrations==UINT64_MAX)return Stop::model_limit;
    if((desc&3)||m.data_prefix(desc,8,false)!=8)return Stop::memory;
    const auto entry=m.read(desc,4),toc=m.read(desc+4,4);
    std::uint32_t instruction=0;
    // A CELL_LV2 v1 descriptor contains two BE32 words. This profile
    // admits only the original main module TOC, biased +0x8000 from its
    // readable GOT anchor. The numeric r2 itself need not map to bytes.
    if(!imports_.callback_target(entry)||!m.fetch32(entry,instruction)||
       toc<0x8000||(toc&3)||toc!=state.initial_toc||
       m.data_prefix(toc-0x8000,4,false)!=4||imports_.callback_target(toc-0x8000))
        return Stop::model_limit;
    state.handler=GcmFlipHandlerRegistration{static_cast<std::uint32_t>(desc),
        static_cast<std::uint32_t>(entry),static_cast<std::uint32_t>(toc)};
    ++state.registrations;
    return Stop::running;
}
Stop Lv2Process::gcm_bind_tile_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI is error_code(u8); valid index sets the bound bit. There
    // is no overlap validation in the primary implementation. This
    // profile requires an already admitted descriptor, not a default tile.
    if(!gcm_bind_tile_enabled_ || !gcm_tile_info_ || main_cpu_!=&p || main_memory_!=&m ||
       !gcm_first_segment_ || !rsx_context_ || !m.has_rsx_context() || p.gpr[3]>UINT8_MAX)
        return Stop::model_limit;
    const auto index=p.gpr[3];
    if(index>=gcm_tile_info_->slots.size()){
        p.gpr[3]=signed_result(0x80210003);return Stop::running;
    }
    const auto& d=gcm_tile_info_->slots[index];
    if(!d || (d->comp!=0 && (!gcm_depth_tile_metadata_enabled_ || d->comp!=9 || rsx_raster_state_)) ||
       std::uint64_t(d->offset)+d->size>m.rsx_local_size() ||
       gcm_tile_info_->bind_requests==UINT64_MAX)return Stop::model_limit;
    gcm_tile_info_->bound[index]=true;
    ++gcm_tile_info_->bind_requests;
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::gcm_tile_info_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI u8,u8,u32,u32,u32,u8,u16,u8; all eight arguments must
    // be canonical for this profile. Firmware validation order is observable.
    if(!gcm_tile_info_ || main_cpu_!=&p || main_memory_!=&m ||
       !gcm_first_segment_ || !rsx_context_ || !m.has_rsx_context())return Stop::model_limit;
    const auto index=p.gpr[3],location=p.gpr[4],offset=p.gpr[5],size=p.gpr[6],
               pitch=p.gpr[7],comp=p.gpr[8],base=p.gpr[9],bank=p.gpr[10];
    if(index>UINT8_MAX||location>UINT8_MAX||offset>UINT32_MAX||size>UINT32_MAX||
       pitch>UINT32_MAX||comp>UINT8_MAX||base>UINT16_MAX||bank>UINT8_MAX)return Stop::model_limit;
    if(index>=gcm_tile_info_->slots.size()||base>=2048||bank>=4){
        p.gpr[3]=signed_result(0x80210003);return Stop::running;
    }
    if((offset&0xffff)||(size&0xffff)||(pitch&0xff)){
        p.gpr[3]=signed_result(0x80210004);return Stop::running;
    }
    if(location>=2||(comp!=0&&(comp<7||comp>12))){
        p.gpr[3]=signed_result(0x80210002);return Stop::running;
    }
    // Only backed local positive discrete pitch descriptors. Compression
    // mode9 is a recorded tag, never interpreted as tiled/compressed data.
    // Valid but unmodelled meanings are explicit stops, not fake success.
    if(location!=0||(comp!=0&&(!gcm_depth_tile_metadata_enabled_||comp!=9||rsx_raster_state_))||
       size==0||pitch==0||tiled_pitch(static_cast<std::uint32_t>(pitch))!=pitch||
       offset+size>m.rsx_local_size()||gcm_tile_info_->requests==UINT64_MAX)return Stop::model_limit;
    gcm_tile_info_->slots[index]=GcmTileDescriptor{static_cast<std::uint8_t>(location),
        static_cast<std::uint8_t>(comp),static_cast<std::uint8_t>(bank),static_cast<std::uint16_t>(base),
        static_cast<std::uint32_t>(offset),static_cast<std::uint32_t>(size),static_cast<std::uint32_t>(pitch)};
    ++gcm_tile_info_->requests;
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::gcm_tiled_pitch_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI is u32(u32); this bounded profile admits only canonical u32
    // arguments from the initialized main process. No tiled surface is bound.
    if(!gcm_tiled_pitch_enabled_ || main_cpu_!=&p || main_memory_!=&m ||
       !gcm_first_segment_ || !rsx_context_ || !m.has_rsx_context() ||
       p.gpr[3]>UINT32_MAX)return Stop::model_limit;
    p.gpr[3]=tiled_pitch(static_cast<std::uint32_t>(p.gpr[3]));
    return Stop::running;
}
Stop Lv2Process::gcm_debug_output_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI is void(s32). Do not invent a return code, do not consume
    // pending FIFO or modify guest memory. Reject unknown numeric values and
    // admission before initialized context rather than silently ignoring them.
    if(!gcm_debug_output_ || main_cpu_!=&p || main_memory_!=&m ||
       !gcm_first_segment_ || !rsx_context_ || !m.has_rsx_context() ||
       p.gpr[3]<1 || p.gpr[3]>3 || gcm_debug_output_->requests==UINT64_MAX)
        return Stop::model_limit;
    gcm_debug_output_->wire_level=static_cast<std::uint8_t>(p.gpr[3]);
    ++gcm_debug_output_->requests;
    return Stop::running;
}
Stop Lv2Process::gcm_graphics_handler_import(Ppu& p,Memory& m) noexcept {
    // Primary PSL1GHT wrapper: void gcmSetGraphicsHandlerEx(opd32*).
    // Only the descriptor registration is modeled, never invocation,
    // a fabricated hardware exception, IRQ or flip delivery.
    if(!gcm_graphics_handler_ || main_cpu_!=&p || main_memory_!=&m || thread_pair_ ||
       !tls_ready_ || p.gpr[13]!=Memory::initial_tls_tp || !gcm_first_segment_ ||
       !rsx_context_ || !m.has_rsx_context())return Stop::model_limit;
    auto& state=*gcm_graphics_handler_;
    const auto desc=p.gpr[3];
    if(!desc){
        if(state.unregistrations==UINT64_MAX)return Stop::model_limit;
        state.handler.reset();++state.unregistrations;return Stop::running;
    }
    if(desc<16 || desc>UINT32_MAX-7 || state.registrations==UINT64_MAX)return Stop::model_limit;
    if((desc&7)||m.data_prefix(desc-16,24,false)!=24)return Stop::memory;
    const auto entry=m.read(desc,4),toc=m.read(desc+4,4);
    std::uint32_t instruction=0;
    // The import's own OPD supplies r2=0: neither that nor the ELF entry
    // register is a trusted application TOC. Verify the original module's
    // paired BE64/BE32 descriptor and its same-data-load GOT anchor instead.
    if(!imports_.callback_module_descriptor(desc,entry,toc)||
       m.read(desc-16,8)!=entry||m.read(desc-8,8)!=toc||
       !imports_.callback_target(entry)||!m.fetch32(entry,instruction)||
       toc<0x8000||(toc&3)||m.data_prefix(toc-0x8000,4,false)!=4||imports_.callback_target(toc-0x8000))
        return Stop::model_limit;
    state.handler=GcmGraphicsHandlerRegistration{static_cast<std::uint32_t>(desc),
        static_cast<std::uint32_t>(entry),static_cast<std::uint32_t>(toc)};
    ++state.registrations;return Stop::running; // void: preserve r3
}
Stop Lv2Process::gcm_label_address_import(Ppu& p,Memory& m) noexcept {
    // Primary ABI is u32* gcmGetLabelAddress(u8 index). Only canonical
    // arguments in the existing owned initialized 256x16-byte bank.
    constexpr std::uint32_t bank_bytes=256*16;
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       p.gpr[13]!=Memory::initial_tls_tp || !gcm_first_segment_ || !rsx_context_ ||
       !rsx_context_->fifo_ready || !m.has_rsx_context() || p.gpr[3]>255 ||
       !m.covers(reports,bank_bytes) || m.data_prefix(reports,bank_bytes,true)!=bank_bytes)
        return Stop::model_limit;
    // A guest address query is not a semaphore operation: do not modify
    // label bytes, queue a signal, advance GET/PUT, or synthesize an IRQ.
    p.gpr[3]=reports+16*p.gpr[3];
    return Stop::running;
}
Stop Lv2Process::gcm_first_segment_import(std::uint32_t nid,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m)return Stop::model_limit;
    constexpr auto ctx_ea=Memory::rsx_device_base;
    constexpr auto table=ctx_ea+0x1000;
    constexpr std::uint32_t gcm_failure=0x802100ff;
    if(nid==0x15bae46b) {
        const auto v=inspect_gcm_init(p,m);
        const auto slot=imports_.spare_slot();
        // This explicitly selected model uses the same bounded modern local
        // capacity independently of the guest PRX producer SDK hint. It owns
        // the complete aligned IO span in its second private mapper object.
        const bool owned_mmapper=second_mmapper_gcm_io_enabled_ && second_mmapper_object_ && tls_ready_ &&
            p.gpr[13]==Memory::initial_tls_tp && second_mmapper_object_->alignment==Memory::mmapper_object_bytes &&
            second_mmapper_object_->flags==0x400 && second_mmapper_object_->size==m.second_mmapper_backing_size() &&
            m.second_mmapper_map_base() && m.second_mmapper_rsx_io_backing(v.io_address,v.io_bytes);
        // Modern first-segment profile only. The PRX producer SDK is an
        // admission hint, not proof of actual firmware SDK version.
        if(gcm_first_segment_ || rsx_context_ || m.has_rsx_device() || m.has_rsx_context() ||
           m.rsx_local_size() || (!owned_mmapper && imports_.producer_sdk()<0x250000) || !slot ||
           !m.covers(*slot,16) || m.read(*slot,8) || m.read(*slot+8,8))return Stop::model_limit;
        if(!v.output32_writable)return Stop::memory;
        if(!v.window32 || !v.io_address_1m || !v.io_size_1m || !v.command_within_io ||
           v.io_bytes>Memory::rsx_io_limit ||
           ((!v.io_readable || !v.io_writable) && !owned_mmapper) || v.command_bytes<GcmFirstSegment::segment_bytes ||
           v.command_bytes%GcmFirstSegment::segment_bytes ||
           !m.rsx_io_backing(v.io_address,v.io_bytes) ||
           (v.output<v.io_address+v.io_bytes && v.io_address<v.output+4))return Stop::model_limit;
        // Real guest backing and map, before committing any caller memory.
        if(!m.map_rsx_device() || !m.allocate_rsx_local(GcmFirstSegment::modern_local_bytes) ||
           !create_rsx_context(m,0x200) || m.map_rsx_io(0,v.io_address,v.io_bytes)!=RsxIoResult::ready) {
            m.close_rsx_resources();rsx_context_.reset();return Stop::model_limit;
        }
        rsx_context_->fifo_get=GcmFirstSegment::first_begin;
        rsx_context_->fifo_ref=UINT32_MAX;rsx_context_->fifo_ready=true;
        m.write(put,4,GcmFirstSegment::first_begin);m.write(get,4,GcmFirstSegment::first_begin);
        m.write(ref,4,UINT32_MAX);
        // ABI's actual 4-word context, one backed segment. The descriptor
        // deliberately routes requests for another segment to a model stop.
        m.write(*slot,4,*slot+8);m.write(*slot+4,4,0);
        m.write(*slot+8,4,0x44000002);m.write(*slot+12,4,0x4e800020);
        m.write(ctx_ea,4,v.io_address+GcmFirstSegment::first_begin);
        m.write(ctx_ea+4,4,v.io_address+GcmFirstSegment::first_end);
        m.write(ctx_ea+8,4,v.io_address+GcmFirstSegment::first_begin);
        m.write(ctx_ea+12,4,*slot);
        // Guest-backed offset tables initialized to unmapped (u16 0xffff).
        // In this restricted profile no import can expose/change these.
        for(unsigned i=0;i<3072+512;++i)m.write(table+2*i,2,UINT16_MAX);
        const auto first=static_cast<std::uint32_t>(v.io_address>>20),count=static_cast<std::uint32_t>(v.io_bytes>>20);
        for(unsigned i=0;i<count;++i) {
            m.write(table+2*(first+i),2,i);
            m.write(table+2*(3072+i),2,first+i);
        }
        gcm_first_segment_=GcmFirstSegment{static_cast<std::uint32_t>(v.io_address),
            static_cast<std::uint32_t>(v.io_bytes),static_cast<std::uint32_t>(v.command_bytes),
            m.rsx_local_size(),ctx_ea,*slot,table};
        if(rsx_reference_init_ideal_rne_enabled_ && rsx_indexed_metadata_){
            // Context initialization reached its fully validated commit
            // boundary. No guest FIFO packet/counter is synthesized.
            auto& metadata=*rsx_indexed_metadata_;
            metadata=RsxIndexedMetadata{};
            metadata.reference_init=RsxReferenceInit::fresh(rsx_context_->id);
            metadata.disable_toggles.fill(0u);
        }
        ++rsx_fifo_stats_.maps;++rsx_fifo_stats_.resets;
        m.write(v.output,4,ctx_ea);p.gpr[3]=0;return Stop::running;
    }
    if(!gcm_first_segment_ || !rsx_context_ || !service_rsx_context(m))return Stop::model_limit;
    const auto& g=*gcm_first_segment_;
    if(nid==0xa547adde){p.gpr[3]=put;return Stop::running;} // real DMA control +0x40
    // Do not let query output aliases overwrite the model-owned context or
    // its control/driver/report areas. Local VRAM and mapped IO are writable.
    const auto allowed_output=[&](std::uint64_t at,std::uint64_t n) {
        return !(at&3) && m.data_prefix(at,n,true)==n &&
               !(at<control+Memory::rsx_context_bytes && Memory::rsx_device_base<at+n);
    };
    if(nid==0xe315a0b2){ // reference CellGcm export is void; preserve caller r3
        const auto out=p.gpr[3];
        if(!allowed_output(out,24))return Stop::memory;
        m.write(out,4,Memory::rsx_local_base);m.write(out+4,4,g.io);
        m.write(out+8,4,g.local_bytes);m.write(out+12,4,g.io_bytes);
        m.write(out+16,4,650000000);m.write(out+20,4,500000000);
        return Stop::running;
    }
    if(nid==0x21ac3697) {
        const auto addr=p.gpr[3],out=p.gpr[4];
        if(addr>UINT32_MAX)return Stop::model_limit;
        std::optional<std::uint32_t> offset;
        if(addr>=Memory::rsx_local_base && addr-Memory::rsx_local_base<m.rsx_local_size())
            offset=static_cast<std::uint32_t>(addr-Memory::rsx_local_base);
        else offset=m.rsx_io_offset(addr);
        if(!offset){p.gpr[3]=signed_result(gcm_failure);return Stop::running;}
        if(!allowed_output(out,4))return Stop::memory;
        m.write(out,4,*offset);p.gpr[3]=0;return Stop::running;
    }
    return Stop::unhandled_import;
}
Stop Lv2Process::rsx_mapping_syscall(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m)return Stop::model_limit;
    if(!rsx_context_ || p.gpr[3]!=rsx_context_->id){
        p.gpr[3]=signed_result(invalid);return Stop::running;
    }
    if(!service_rsx_context(m))return Stop::model_limit;
    if(number==674) {
        // Only idle reset with equal GET and PUT; no jump/active work or
        // unsupported context attributes. Reset preserves current REF.
        const auto a=p.gpr[5],b=p.gpr[6];
        if(p.gpr[4]!=1 || a!=b || p.gpr[7] || p.gpr[8] || !m.read_rsx_io_word(a))return Stop::model_limit;
        auto& ctx=*rsx_context_;
        ctx.fifo_get=static_cast<std::uint32_t>(a);ctx.fifo_ready=true;
        m.write(get,4,a);m.write(put,4,b);
        ++rsx_fifo_stats_.resets;p.gpr[3]=0;return Stop::running;
    }
    RsxIoResult result;
    if(number==672) {
        // No guessed memory ordering semantics for optional flags.
        if(p.gpr[7])return Stop::model_limit;
        result=m.map_rsx_io(p.gpr[4],p.gpr[5],p.gpr[6]);
        if(result==RsxIoResult::ready)++rsx_fifo_stats_.maps;
    }else{
        result=m.unmap_rsx_io(p.gpr[4],p.gpr[5]);
        if(result==RsxIoResult::ready)++rsx_fifo_stats_.unmaps;
    }
    if(result==RsxIoResult::conflict)return Stop::model_limit;
    p.gpr[3]=signed_result(result==RsxIoResult::ready?0:invalid);return Stop::running;
}
bool Lv2Process::create_rsx_context(Memory& m,std::uint32_t mode) noexcept {
    if(rsx_context_ || rsx_context_generation_==0xffff || !m.map_rsx_context())return false;
    // IDs match the reference families; monotonically increased model IDs
    // prevent a previously freed token from targeting a new allocation.
    const auto generation=rsx_context_generation_++;
    rsx_context_.emplace(IdleRsxContext{0x55555555u+generation,
        0x8d000001u+generation,0x0e000001u+generation,mode});
    // Data and reserved bytes are pre-zeroed. Serialize known fixture fields
    // to guest-order explicitly, not via a C++ struct's native ABI.
    m.write(driver+0x0,4,0x211);m.write(driver+0x4,4,0x5c);
    m.write(driver+0x8,4,m.rsx_local_size());m.write(driver+0xc,4,1);
    m.write(driver+0x10,4,500000000);m.write(driver+0x14,4,650000000);
    m.write(driver+0x2c,4,0x1000);m.write(driver+0x30,4,0);
    m.write(driver+0x34,4,0x1400);m.write(driver+0x50,4,rsx_context_->mode);
    m.write(handler_queue,4,rsx_context_->queue);
    // Initial raw DMA control values are zero, unlike default GCM REF.
    // Unsignalled report/notify timestamps and reference-model semaphores.
    constexpr std::array<std::uint32_t,4> initial_semaphore{0x1337c0d3,0x1337babe,0x1337beef,0x1337f001};
    for(unsigned i=0;i<1024;++i)m.write(reports+4*i,4,initial_semaphore[i%4]);
    for(unsigned i=0;i<64;++i)m.write(reports+0x1000+16*i,8,UINT64_MAX);
    for(unsigned i=0;i<2048;++i){
        const auto entry=reports+0x1400+16*i;
        m.write(entry,8,UINT64_MAX);m.write(entry+12,4,UINT32_MAX);
    }
    return true;
}
Stop Lv2Process::rsx_context_syscall(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m) return Stop::model_limit;
    if(number==670) {
        // This is the explicit idle context profile, not a graphics init. Only
        // main-memory FIFO modes without optional debug/local-FIFO semantics.
        if(rsx_context_ || (p.gpr[8]!=0 && p.gpr[8]!=0x200) || rsx_context_generation_==0xffff)
            return Stop::model_limit;
        if(!rsx_handle_ || !m.rsx_local_size()) {
            p.gpr[3]=signed_result(invalid);return Stop::running;
        }
        if(p.gpr[7]!=rsx_handle_) return Stop::model_limit;
        const std::array<std::uint64_t,4> out{p.gpr[3],p.gpr[4],p.gpr[5],p.gpr[6]};
        constexpr std::array<unsigned,4> width{4,8,8,8};
        for(std::size_t i=0;i<out.size();++i) if(!m.valid_output(out[i],width[i]))return Stop::memory;
        for(std::size_t i=0;i<out.size();++i) for(std::size_t j=i+1;j<out.size();++j)
            if(out[i]<out[j]+width[j] && out[j]<out[i]+width[i])return Stop::memory;
        if(!create_rsx_context(m,static_cast<std::uint32_t>(p.gpr[8]))){p.gpr[3]=signed_result(no_mem);return Stop::running;}
        m.write(out[0],4,rsx_context_->id);m.write(out[1],8,control);
        m.write(out[2],8,driver);m.write(out[3],8,reports);
        p.gpr[3]=0;return Stop::running;
    }
    if(number==671) {
        if(!rsx_context_ || p.gpr[3]!=rsx_context_->id){
            p.gpr[3]=signed_result(invalid);return Stop::running;
        }
        if(rsx_context_->pending || !m.free_rsx_context())return Stop::model_limit;
        rsx_context_.reset();p.gpr[3]=0;return Stop::running;
    }
    // sys_event_queue_tryreceive(131): only this process's context PPU queue.
    // No vblank interrupts are produced while the deliberately idle mode
    // is active. The shared count result therefore describes actual state.
    if(!rsx_context_ || p.gpr[3]!=rsx_context_->queue) {
        p.gpr[3]=signed_result(0x80010005u);return Stop::running; // CELL_ESRCH
    }
    const auto array=p.gpr[4],size=p.gpr[5],count=p.gpr[6];
    if(size>IdleRsxContext::queue_capacity) return Stop::model_limit;
    if(!m.valid_output(count,4) ||
       (size && ((array&7) || m.data_prefix(array,size*32,true)!=size*32 ||
                 (array<count+4 && count<array+size*32))))return Stop::memory;
    const auto actual=std::min<std::uint64_t>(size,rsx_context_->pending);
    for(std::size_t i=0;i<actual;++i)for(std::size_t j=0;j<4;++j)
        m.write(array+32*i+8*j,8,rsx_context_->events[i][j]);
    if(actual)std::move(rsx_context_->events.begin()+static_cast<std::ptrdiff_t>(actual),
              rsx_context_->events.begin()+static_cast<std::ptrdiff_t>(rsx_context_->pending),
              rsx_context_->events.begin());
    rsx_context_->pending-=static_cast<std::size_t>(actual);
    m.write(count,4,actual);
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::rsx_resource_syscall(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m) return Stop::model_limit;
    if(number==675) { // sys_rsx_device_map(u64* device, u64* unused, u32 dev_id)
        if(p.gpr[5]!=8) return Stop::model_limit;
        if(!m.valid_output(p.gpr[3],8)) return Stop::memory;
        if(!m.map_rsx_device()) p.gpr[3]=signed_result(no_mem);
        else {
            m.write(p.gpr[3],8,Memory::rsx_device_base);
            p.gpr[3]=0; // r4's target is expressly unused
        }
        return Stop::running;
    }
    if(number==668) { // sys_rsx_memory_allocate(u32* handle, u64* address, u64 size, ...)
        const auto h=p.gpr[3],a=p.gpr[4],size=p.gpr[5];
        // Documented default GCM signature only. Query-size zero and unknown
        // flags are intentionally not treated as actual hardware results.
        if(!size || size%Memory::rsx_device_bytes || size>Memory::rsx_local_limit ||
           p.gpr[6]!=8 || p.gpr[7]!=0x300000 || p.gpr[8]!=16 || p.gpr[9]!=8)
            return Stop::model_limit;
        if(!m.valid_output(h,4) || !m.valid_output(a,8) ||
           (h<a+8 && a<h+4)) return Stop::memory;
        if(rsx_generation_==0xffff) return Stop::model_limit;
        if(rsx_handle_ || !m.allocate_rsx_local(size)) {
            p.gpr[3]=signed_result(no_mem);
            return Stop::running;
        }
        // Guest-opaque token, starts at reference implementation's conventional
        // value, increments to prevent an old handle freeing a newer allocation.
        rsx_handle_=0x5a5a5a5bu+rsx_generation_++;
        m.write(h,4,rsx_handle_);
        m.write(a,8,Memory::rsx_local_base);
        p.gpr[3]=0;
        return Stop::running;
    }
    // No context is created by this profile. Free only the live token;
    // unverified wrong-handle semantics remain a model boundary.
    if(rsx_context_ || !rsx_handle_ || p.gpr[3]!=rsx_handle_) return Stop::model_limit;
    if(!m.free_rsx_local()) return Stop::model_limit;
    rsx_handle_=0;p.gpr[3]=0;
    return Stop::running;
}

Stop Lv2Process::disconnected_pad_info(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       p.gpr[13]!=Memory::initial_tls_tp)return Stop::model_limit;
    // PSL1GHT old padInfo: 3 BE-u32, 127 BE-u16 vendor IDs, 127
    // BE-u16 product IDs, 127 u8 status values and one ABI tail pad.
    // Reference checks initialization, then NULL, then clears the complete
    // old structure. No host device state or intercepted input is inferred.
    if(!disconnected_pad_io_){p.gpr[3]=signed_result(0x80121104u);return Stop::running;}
    const auto out=p.gpr[3];
    if(!out){p.gpr[3]=signed_result(0x80121102u);return Stop::running;}
    constexpr auto bytes=DisconnectedPadIo::old_info_bytes;
    const auto& state=*disconnected_pad_io_;
    if(!state.max_connect || state.max_connect>7 ||
       std::any_of(state.connected.begin(),state.connected.end(),[](bool x){return x;}) ||
       std::any_of(state.port_settings.begin(),state.port_settings.end(),[](auto x){return x!=0;}))
        return Stop::model_limit;
    // This profile admits only a wholly owned, ordinary main-stack result.
    // Validate the entire 648-byte writable span before modifying any byte.
    if((out&3) || out<m.main_stack_begin() || out>Memory::stack_end-bytes ||
       m.data_prefix(out,bytes,true)!=bytes)return Stop::memory;
    m.clear(out,bytes);
    m.write(out,4,state.max_connect);
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::disconnected_pad_init(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       p.gpr[13]!=Memory::initial_tls_tp)return Stop::model_limit;
    // PSL1GHT ioPadInit(u32) and reference cellPadInit: existing
    // configuration takes precedence over parameter validation.
    if(disconnected_pad_io_){p.gpr[3]=signed_result(0x80121103u);return Stop::running;}
    const auto max_connect=static_cast<std::uint32_t>(p.gpr[3]);
    if(!max_connect || max_connect>127){p.gpr[3]=signed_result(0x80121102u);return Stop::running;}
    // This scope owns only physical ports 1..7. ABI-valid larger requests
    // stay explicit model limits, not invalid parameters.
    if(max_connect>7)return Stop::model_limit;
    disconnected_pad_io_.emplace();
    disconnected_pad_io_->max_connect=max_connect;
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::import_spu_image(Ppu& p,Memory& m) noexcept {
    const auto out=p.gpr[3],source=p.gpr[4],mode=p.gpr[5],sp=p.gpr[1];
    // Single main, immutable high sparse plaintext source, owned stack output.
    // Direct mode and every non-ELF format remain unsupported.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !spu_resource_limits_ || spu_image_reference_ || !m.spu_image_backing().empty() || mode ||
       (spu_group_reference_ && spu_group_reference_->closed_image_id) ||
       spu_image_next_id_>0x220000ffu || (out&3) || sp<m.main_stack_begin() ||
       sp>Memory::stack_end-0x30 || out<sp+0x30 || out>Memory::stack_end-16 ||
       m.data_prefix(out,16,true)!=16 || source<Memory::sparse_image_begin || source>=Memory::sparse_image_end ||
       !m.covers_sparse_image(source,52) || m.writable_sparse_range(source,52))return Stop::model_limit;
    constexpr std::uint64_t cap=Memory::spu_image_backing_bytes;
    const auto limit=m.data_prefix(source,cap,false);
    if(limit<52)return Stop::model_limit;
    const auto get=[&](std::uint64_t offset,unsigned n){return m.read(source+offset,n);};
    if(get(0,4)!=0x7f454c46 || get(4,4)!=0x01020100 || get(16,4)!=0x00020017 || get(40,2)!=52)return Stop::model_limit;
    const auto phoff=get(28,4),shoff=get(32,4),phnum=get(44,2),shnum=get(48,2);
    const auto fits=[&](std::uint64_t off,std::uint64_t len){return off<=limit && len<=limit-off;};
    if(get(42,2)!=32 || !phnum || phnum>32 || !fits(phoff,phnum*32) ||
       shnum>128 || (shnum && (get(46,2)!=40 || !fits(shoff,shnum*40))))return Stop::model_limit;
    std::uint64_t extent=std::max<std::uint64_t>(52,phoff+phnum*32);
    if(shnum)extent=std::max(extent,shoff+shnum*40);
    Lv2SpuImageReference staged{spu_image_next_id_,static_cast<std::uint32_t>(out),0,0,0,{}};
    const auto append=[&](std::uint32_t type,std::uint64_t ls,std::uint64_t size,std::uint64_t off){
        if(staged.segment_count>=staged.segments.size() || ls>UINT32_MAX || size>UINT32_MAX || off>UINT32_MAX)return false;
        staged.segments[staged.segment_count++]={type,static_cast<std::uint32_t>(ls),static_cast<std::uint32_t>(size),static_cast<std::uint32_t>(off)};return true;
    };
    for(std::uint64_t i=0;i<phnum;++i){
        const auto h=phoff+32*i,type=get(h,4),off=get(h+4,4),ls=get(h+8,4),fs=get(h+16,4),ms=get(h+20,4);
        if((type!=1 && type!=4) || !fits(off,fs))return Stop::model_limit;
        extent=std::max(extent,off+fs);
        if(type==1){
            if(fs>ms || ls>Spu::local_size || ms>Spu::local_size-ls)return Stop::model_limit;
            if(fs&&!append(1,ls,fs,off))return Stop::model_limit;
            if(ms>fs&&!append(2,ls+fs,ms-fs,0))return Stop::model_limit;
        }else{
            // Open reference exposes the first 32 name bytes as INFO;
            // exact note validity remains the strict loader's responsibility.
            if(fs<52 || !append(4,0,32,off+20))return Stop::model_limit;
        }
    }
    for(std::uint64_t i=0;i<shnum;++i){
        const auto h=shoff+40*i,type=get(h+4,4),off=get(h+16,4),size=get(h+20,4);
        if(type!=0 && type!=8){if(!fits(off,size))return Stop::model_limit;extent=std::max(extent,off+size);}
    }
    if(!staged.segment_count || extent>cap || staged.segment_count>(cap-extent)/24u || !m.covers_sparse_image(source,extent) || m.writable_sparse_range(source,extent))return Stop::model_limit;
    try {
        std::vector<std::uint8_t> file(static_cast<std::size_t>(extent));
        for(std::size_t i=0;i<file.size();++i)file[i]=static_cast<std::uint8_t>(get(i,1));
        // Independent existing strict ELF32 validation, staged in ephemeral LS.
        // No SPU thread exists; durable object owns the exact immutable input.
        Memory local(Spu::local_size);
        const auto result=load_spu_elf(file,local);
        if(!result || !m.reserve_spu_image_backing(file))return Stop::model_limit;
        staged.entry=result.entry;staged.elf_bytes=static_cast<std::uint32_t>(extent);
    }catch(const std::bad_alloc&){return Stop::model_limit;}
    // Opaque kernel-owned image descriptor: no exposed segment pointer or LS PC.
    m.write(out,4,1);m.write(out+4,4,staged.id);m.write(out+8,4,0);m.write(out+12,4,0);
    spu_image_reference_=staged;++spu_image_next_id_;p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::close_spu_image(Ppu& p,Memory& m) noexcept {
    const auto out=p.gpr[3],sp=p.gpr[1];
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !spu_image_reference_ ||
       out!=spu_image_reference_->descriptor || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 ||
       out<sp+0x30 || out>Memory::stack_end-16 || m.data_prefix(out,16,true)!=16 ||
       m.read(out,4)!=1 || m.read(out+4,4)!=spu_image_reference_->id || m.read(out+8,4) || m.read(out+12,4) ||
       m.spu_image_backing().size()!=Memory::spu_image_backing_bytes)return Stop::model_limit;
    if(spu_group_reference_&&spu_group_reference_->initialized_threads){
        // Public reference distinguishes image handle retirement from a
        // group destroy. Only admit the already completed, joined one-shot
        // group, with every owner still independently holding its exact LS.
        // No subsequent deployment/restart or new image while this retired
        // association is live. Event port and group backing stay owned.
        const auto& group=*spu_group_reference_;const auto& image=*spu_image_reference_;
        if(!joined_spu_image_close_reference_enabled_ || !group.started || !group.completed || !group.joined ||
           group.closed_image_id || group.initialized_threads!=group.count || group.exited_threads!=group.count ||
           m.spu_group_context_backing().size()!=group.context_bytes || !valid_spu_user_event_connections())return Stop::model_limit;
        std::uint32_t finished=0;
        for(std::size_t i=0;i<spu_thread_references_.size();++i){
            const auto& t=spu_thread_references_[i];const auto& active=running_spu_references_[i];
            if(!t&&!active)continue;
            if(!t||!active||t->context||t->slot!=i||i>=group.count||t->group_id!=group.id||t->image_id!=image.id||t->entry!=image.entry||
               !active->context||active->context->local.size()!=Spu::local_size||active->context->local.has_sparse_image()||
               !active->thread_exit_status||!active->stop||active->stop->reason!=Stop::signal||active->stop->detail!=0x102||
               active->signal_wait||active->decrementer_wait||active->mailbox_wait)return Stop::model_limit;
            ++finished;
        }
        if(finished!=group.count)return Stop::model_limit;
        spu_group_reference_->closed_image_id=image.id;
    }
    m.close_spu_image_backing();spu_image_reference_.reset();p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::create_spu_group(Ppu& p,Memory& m) noexcept {
    const auto out=p.gpr[3],count=p.gpr[4],prio=p.gpr[5],attr=p.gpr[6],sp=p.gpr[1];
    // Normal, unprivileged, one empty group in this explicit single-main profile.
    // No managed SPU is created or activated simply by reserving this group.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_resource_limits_ ||
       spu_group_reference_ || !m.spu_group_context_backing().empty() || !count ||
       count>spu_resource_limits_->managed_limit || count>spu_resource_limits_->requested_total ||
       prio<16 || prio>255 || spu_group_next_id_>0x0400ff00u || ((out|attr)&3) ||
       sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || out<sp+0x30 || out>Memory::stack_end-4 ||
       attr<sp+0x30 || attr>Memory::stack_end-12 || (out<attr+12 && attr<out+4) ||
       m.data_prefix(out,4,true)!=4 || m.data_prefix(attr,12,false)!=12 || m.read(attr+8,4))return Stop::model_limit;
    const auto len=m.read(attr,4),name=m.read(attr+4,4);
    if(len>128 || (!len && name) || (len && (!m.covers_sparse_image(name,len) || m.writable_sparse_range(name,len))))return Stop::model_limit;
    Lv2SpuGroupReference staged{spu_group_next_id_,static_cast<std::uint32_t>(count),static_cast<std::uint32_t>(prio),
        static_cast<std::uint32_t>(len),static_cast<std::uint32_t>(count*Spu::local_size),0,{}};
    for(std::uint64_t i=0;i<len;++i){
        const auto ch=m.read(name+i,1);
        if((i==len-1)!=(!ch))return Stop::model_limit;
        staged.name[static_cast<std::size_t>(i)]=static_cast<std::uint8_t>(ch);
    }
    if(!m.reserve_spu_group_context(staged.count))return Stop::model_limit;
    m.write(out,4,staged.id);spu_group_reference_=staged;spu_group_next_id_+=0x100;p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::destroy_spu_group(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !spu_group_reference_ ||
       p.gpr[3]!=spu_group_reference_->id || m.spu_group_context_backing().size()!=spu_group_reference_->context_bytes ||
       !valid_spu_user_event_connections())return Stop::model_limit;
    if(spu_group_reference_->started){
        // Separate joined cleanup admission. Preserve actual completed owners
        // until disconnect and destroy; no destruction of unjoined/runnable
        // members or queues with still-attached user ports in this profile.
        if(!joined_spu_cleanup_reference_enabled_ || !spu_group_reference_->completed || !spu_group_reference_->joined ||
           spu_group_reference_->exited_threads!=spu_group_reference_->count)return Stop::model_limit;
        std::uint32_t finished=0;
        for(std::size_t i=0;i<spu_thread_references_.size();++i){
            const auto& t=spu_thread_references_[i];const auto& active=running_spu_references_[i];
            if(!t&&!active)continue;
            if(!t||!active||t->context||t->group_id!=spu_group_reference_->id||
               (spu_group_reference_->closed_image_id && t->image_id!=spu_group_reference_->closed_image_id)||!active->context||!active->thread_exit_status||
               !active->stop||active->stop->reason!=Stop::signal||active->stop->detail!=0x102||
               std::any_of(t->user_event_connections.begin(),t->user_event_connections.end(),[](auto id){return id!=0;}))return Stop::model_limit;
            ++finished;
        }
        if(finished!=spu_group_reference_->count)return Stop::model_limit;
    }else{
        std::uint32_t dormant=0;
        for(const auto& t:spu_thread_references_)if(t){
            if(!spu_thread_reference_enabled_ || t->group_id!=spu_group_reference_->id || !t->context)return Stop::model_limit;
            ++dormant;
        }
        if(dormant!=spu_group_reference_->initialized_threads)return Stop::model_limit;
    }
    close_spu_thread_references();m.close_spu_group_context();spu_group_reference_.reset();p.gpr[3]=0;return Stop::running;
}
bool Lv2Process::valid_spu_group_exception_connection() const noexcept {
    const auto id=spu_group_reference_?spu_group_reference_->exception_queue_id:0;
    bool found=false;
    for(const auto& queue:owned_event_queues_)if(queue){
        const bool attached=id && queue->id==id;
        if(queue->group_exception_refs!=(attached?1u:0u))return false;
        if(attached){
            if(found || queue->type!=1)return false;
            found=true;
        }
    }
    return !id || (found && spu_group_exception_queue_reference_enabled_ && !spu_group_reference_->started);
}
bool Lv2Process::valid_spu_user_event_connections() const noexcept {
    if(!valid_spu_group_exception_connection() || !valid_owned_local_event_ports())return false;
    std::array<std::uint32_t,owned_event_queue_limit_> connections{};
    for(const auto& t:spu_thread_references_)if(t)for(auto id:t->user_event_connections)if(id){
        bool found=false;
        for(std::size_t i=0;i<owned_event_queues_.size();++i)if(owned_event_queues_[i]&&owned_event_queues_[i]->id==id){++connections[i];found=true;break;}
        if(!found)return false;
    }
    for(std::size_t i=0;i<owned_event_queues_.size();++i)if(owned_event_queues_[i]&&owned_event_queues_[i]->ports!=connections[i])return false;
    return true;
}
void Lv2Process::close_spu_thread_references() noexcept {
    for(auto& active:running_spu_references_)active.reset();
    next_running_spu_=0;
    if(spu_group_reference_ && spu_group_reference_->exception_queue_id){
        for(auto& q:owned_event_queues_)if(q&&q->id==spu_group_reference_->exception_queue_id&&q->group_exception_refs){--q->group_exception_refs;break;}
        spu_group_reference_->exception_queue_id=0;
    }
    // The group destroy path preflights all references. Process exit always
    // releases the entire queue registry after these thread records.
    for(auto& thread:spu_thread_references_)if(thread){
        for(auto id:thread->user_event_connections)if(id)for(auto& queue:owned_event_queues_)
            if(queue&&queue->id==id&&queue->ports){--queue->ports;break;}
        thread.reset();
    }
}
Stop Lv2Process::initialize_spu_thread(Ppu& p,Memory& m) noexcept {
    const auto out=p.gpr[3],gid=p.gpr[4],slot=p.gpr[5],image=p.gpr[6],attr=p.gpr[7],args=p.gpr[8],sp=p.gpr[1];
    // A real dormant thread object only. No running state or guest-visible
    // LS mapping or startup register setup. DEC option2 may stage metadata
    // only in the explicit shared-owner profile; async flags remain refused.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_group_reference_ || !spu_image_reference_ ||
       gid!=spu_group_reference_->id || spu_group_reference_->started || slot>=spu_group_reference_->count || slot>=spu_thread_references_.size() ||
       spu_thread_references_[slot] || spu_group_reference_->initialized_threads>=spu_group_reference_->count ||
       m.spu_group_context_backing().size()!=spu_group_reference_->context_bytes ||
       m.spu_image_backing().size()!=Memory::spu_image_backing_bytes || image!=spu_image_reference_->descriptor ||
       ((out|image|attr)&3) || (args&7) || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30)return Stop::model_limit;
    // raw172 output is a four-byte guest thread ID, not inherently a
    // stack address. Separate opt-in admits only the process's first owned
    // RW mmapper backing, no general HLE pointer/allocator relaxation.
    constexpr auto map_base=Memory::mmapper_map_base,map_size=Memory::mmapper_object_bytes;
    const bool mapped_out=spu_thread_mapped_output_reference_enabled_ && !mmapper_teardown_started_ && !rsx_context_ &&
        !second_mmapper_object_ && !m.second_mmapper_backing_size() && mmapper_address_reservation_ &&
        mmapper_address_reservation_->base==map_base && mmapper_address_reservation_->size==0x10000000 &&
        mmapper_memory_object_ && mmapper_memory_object_->id==0x08000001 && mmapper_memory_object_->size==map_size &&
        mmapper_memory_object_->alignment==map_size && mmapper_memory_object_->flags==0x400 &&
        m.mmapper_mapped() && m.mmapper_backing_size()==map_size && m.owned_first_mmapper_range(out,4);
    if(mapped_out){
        for(const auto& q:lwmutex_queues())if(out<std::uint64_t{q.control}+24 && q.control<out+4)return Stop::model_limit;
        for(std::size_t i=0;i<sparse_spinlock_count_;++i){const auto a=sparse_spinlocks_[i].address;
            if(out<a+4 && a<out+4)return Stop::model_limit;}
    }
    const std::array<std::uint64_t,4> addr{out,image,attr,args};
    constexpr std::array<std::uint64_t,4> size{4,16,12,32};
    for(unsigned i=0;i<addr.size();++i){
        if(!(i==0&&mapped_out) && (addr[i]<sp+0x30 || addr[i]>Memory::stack_end-size[i] || m.data_prefix(addr[i],size[i],i==0)!=size[i]))return Stop::model_limit;
        for(unsigned j=0;j<i;++j)if(addr[i]<addr[j]+size[j]&&addr[j]<addr[i]+size[i])return Stop::model_limit;
    }
    const auto& img=*spu_image_reference_;const auto& group=*spu_group_reference_;
    if(m.read(image,4)!=1 || m.read(image+4,4)!=img.id || m.read(image+8,8) ||
       !img.elf_bytes || img.elf_bytes>m.spu_image_backing().size() || img.entry>Spu::local_size-4 || (img.entry&3) ||
       !img.segment_count || img.segment_count>img.segments.size())return Stop::model_limit;
    const auto name=m.read(attr,4),len=m.read(attr+4,4),option=m.read(attr+8,4);
    const bool synchronized_dec=option==2 && spu_group_decrementer_sync_reference_enabled_ && p.timebase_reference();
    if((option&&!synchronized_dec) || len>128 || (!len&&name) || (len&&(!m.covers_sparse_image(name,len)||m.writable_sparse_range(name,len))))return Stop::model_limit;
    const auto tid=(group.initialized_threads<<24)|(group.id&0xffffffu);
    Lv2DormantSpuThreadReference staged{tid,group.id,static_cast<std::uint32_t>(slot),img.id,img.entry,
        static_cast<std::uint32_t>(len),static_cast<std::uint32_t>(option),{},{},nullptr};
    for(std::uint64_t i=0;i<len;++i){const auto ch=m.read(name+i,1);if((i==len-1)!=(!ch))return Stop::model_limit;
        staged.name[static_cast<std::size_t>(i)]=static_cast<std::uint8_t>(ch);}
    for(unsigned i=0;i<4;++i)staged.arguments[i]=m.read(args+8*i,8);
    if(spu_owned_mapped_dma_return_put_reference_enabled_&&mapped_out)staged.mapped_id_output=static_cast<std::uint32_t>(out);
    try {
        auto context=std::make_unique<Spu>(spu_sfx_reserved_input_experimental_enabled_?SpuSfxCarryProfile::low_bit_only_experimental:SpuSfxCarryProfile::strict_reserved);
        const auto backing=m.spu_image_backing().first(img.elf_bytes);
        // Preflight every owned COPY/FILL/INFO record before the independent
        // private deployment. INFO is name metadata, never local-store data.
        for(unsigned i=0;i<img.segment_count;++i){
            const auto& seg=img.segments[i];
            if(!seg.size || (seg.type!=1&&seg.type!=2&&seg.type!=4))return Stop::model_limit;
            if(seg.type==1||seg.type==4){if(seg.offset>backing.size()||seg.size>backing.size()-seg.offset)return Stop::model_limit;}
            if(seg.type==4){if(seg.size!=32)return Stop::model_limit;continue;}
            if(seg.ls>Spu::local_size || seg.size>Spu::local_size-seg.ls || (seg.ls|seg.size)&15u ||
               (seg.type==2&&seg.offset))return Stop::model_limit;
            for(unsigned j=0;j<i;++j){const auto& earlier=img.segments[j];if(earlier.type!=4 && seg.ls<earlier.ls+earlier.size && earlier.ls<seg.ls+seg.size)return Stop::model_limit;}
        }
        for(unsigned i=0;i<img.segment_count;++i){const auto& seg=img.segments[i];
            if(seg.type==1)context->local.copy(seg.ls,backing.subspan(seg.offset,seg.size));
            else if(seg.type==2)context->local.clear(seg.ls,seg.size);
        }
        // Actual dormant LS storage is private physical backing (bounded to
        // six contexts), separate from the already charged group reservation.
        // SPU PC/GPR and channels remain reset; entry and args are staged.
        staged.context=std::move(context);
    } catch(const std::bad_alloc&) {return Stop::model_limit;}
    spu_thread_references_[slot].emplace(std::move(staged));++spu_group_reference_->initialized_threads;
    m.write(out,4,tid);p.gpr[3]=0;return Stop::running;
}
Lv2DormantSpuThreadReference* Lv2Process::find_owned_dormant_spu_thread(std::uint64_t id,Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_group_reference_ || !spu_image_reference_)return nullptr;
    for(auto& thread:spu_thread_references_)if(thread&&thread->id==id){
        if(thread->group_id!=spu_group_reference_->id || thread->image_id!=spu_image_reference_->id || !thread->context)return nullptr;
        return &*thread;
    }
    return nullptr;
}
Stop Lv2Process::configure_spu_thread_signal(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    auto* thread=find_owned_dormant_spu_thread(p.gpr[3],p,m);
    if(!thread)return Stop::model_limit;
    const auto value=p.gpr[4];
    // Two documented OR/overwrite mode bits. This config changes metadata
    // only: no signal register write, delivery, wake or SPU execution.
    if(number==187){if(value>3)return Stop::model_limit;thread->signal_config=static_cast<std::uint32_t>(value);}
    else if(number==188){
        const auto sp=p.gpr[1];
        if((value&7) || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || value<sp+0x30 ||
           value>Memory::stack_end-8 || m.data_prefix(value,8,true)!=8)return Stop::model_limit;
        m.write(value,8,thread->signal_config);
    }else return Stop::model_limit;
    p.gpr[3]=0;return Stop::running;
}
Lv2DormantSpuThreadReference* Lv2Process::find_joined_spu_thread(std::uint64_t id,Ppu& p,Memory& m) noexcept {
    if(!joined_spu_cleanup_reference_enabled_ || main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !spu_group_reference_ || !spu_group_reference_->completed || !spu_group_reference_->joined)return nullptr;
    const auto image_id=spu_image_reference_?spu_image_reference_->id:spu_group_reference_->closed_image_id;
    if(!image_id || (!spu_image_reference_ && (!joined_spu_image_close_reference_enabled_ ||
       !m.spu_image_backing().empty() || !spu_group_reference_->closed_image_id)))return nullptr;
    for(std::size_t i=0;i<spu_thread_references_.size();++i)if(auto& thread=spu_thread_references_[i];thread&&thread->id==id){
        const auto& active=running_spu_references_[i];
        if(thread->group_id!=spu_group_reference_->id || thread->image_id!=image_id || thread->context ||
           !active || !active->context || !active->thread_exit_status || !active->stop || active->stop->reason!=Stop::signal || active->stop->detail!=0x102)return nullptr;
        return &*thread;
    }
    return nullptr;
}
Stop Lv2Process::connect_spu_user_event(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    auto* thread=find_owned_dormant_spu_thread(p.gpr[3],p,m);
    if(!thread&&number==192)thread=find_joined_spu_thread(p.gpr[3],p,m);
    if(!thread || !valid_spu_user_event_connections())return Stop::model_limit;
    const auto type=number==191?p.gpr[5]:p.gpr[4],port=number==191?p.gpr[6]:p.gpr[5];
    if(type!=1 || port>=thread->user_event_connections.size())return Stop::model_limit;
    auto& connection=thread->user_event_connections[port];
    // Bounded owned PPU-queue user port attachment only. Neither creation
    // nor disconnection emits an event, touches SPU state or wakes a CPU.
    if(number==191){
        if(connection)return Stop::model_limit;
        for(auto& queue:owned_event_queues_)if(queue&&queue->id==p.gpr[4]){
            if(queue->type!=1 || queue->ports>=spu_thread_references_.size()*thread->user_event_connections.size())return Stop::model_limit;
            connection=queue->id;++queue->ports;p.gpr[3]=0;return Stop::running;
        }
    }else if(number==192){
        if(!connection)return Stop::model_limit;
        for(auto& queue:owned_event_queues_)if(queue&&queue->id==connection){
            if(!queue->ports)return Stop::model_limit;
            --queue->ports;connection=0;p.gpr[3]=0;return Stop::running;
        }
    }
    return Stop::model_limit;
}
Stop Lv2Process::connect_spu_common_event_port(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    // Explicit, completely initialized dormant normal group only. All member
    // links are the same owned user-port records used by raw191/192. Attachment
    // itself cannot emit events, execute SPUs or wake a CPU.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !spu_group_reference_ || !spu_image_reference_ || !valid_spu_user_event_connections())return Stop::model_limit;
    const auto& group=*spu_group_reference_;
    if(p.gpr[3]!=group.id || group.started || !group.count || group.initialized_threads!=group.count ||
       group.count>spu_thread_references_.size() || m.spu_group_context_backing().size()!=group.context_bytes)return Stop::model_limit;
    for(std::size_t i=0;i<spu_thread_references_.size();++i){
        const auto& t=spu_thread_references_[i];
        if(running_spu_references_[i])return Stop::model_limit;
        if(i>=group.count){if(t)return Stop::model_limit;continue;}
        if(!t || !t->context || t->slot!=i || t->group_id!=group.id || t->image_id!=spu_image_reference_->id)return Stop::model_limit;
    }
    if(number==251){
        const auto qid=p.gpr[4],requested=p.gpr[5],out=p.gpr[6],sp=p.gpr[1];
        // Preflight the one-byte guest result before changing any link. No
        // mapped or host address output admission in this dormant profile.
        if(!requested || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 ||
           out<sp+0x30 || out>=Memory::stack_end || m.data_prefix(out,1,true)!=1)return Stop::model_limit;
        Lv2OwnedEventQueueReference* queue=nullptr;
        for(auto& q:owned_event_queues_)if(q&&q->id==qid){queue=&*q;break;}
        if(!queue || queue->type!=1 || queue->ports>spu_thread_references_.size()*64u-group.count)return Stop::model_limit;
        // Public ABI uses a 64-bit eligible-port mask. Choose the lowest
        // numbered port which is unoccupied on every initialized member.
        std::optional<unsigned> selected;
        for(unsigned port=0;port<64;++port){
            if(!(requested&(std::uint64_t{1}<<port)))continue;
            bool free=true;
            for(unsigned i=0;i<group.count;++i)if(spu_thread_references_[i]->user_event_connections[port]){free=false;break;}
            if(free){selected=port;break;}
        }
        if(!selected)return Stop::model_limit;
        // All fallible checks are complete; no allocation or scheduler call.
        m.write(out,1,*selected);
        for(unsigned i=0;i<group.count;++i)spu_thread_references_[i]->user_event_connections[*selected]=queue->id;
        queue->ports+=group.count;
    }else if(number==252){
        const auto port=p.gpr[4];if(port>=64)return Stop::model_limit;
        // Disconnect all members at this port, including independent raw191
        // attachments to different queues. Empty links are already detached.
        // Stage each decrement by owned queue and validate before committing.
        std::array<std::uint32_t,owned_event_queue_limit_> detach{};
        for(unsigned i=0;i<group.count;++i){
            const auto id=spu_thread_references_[i]->user_event_connections[port];if(!id)continue;
            bool found=false;
            for(std::size_t j=0;j<owned_event_queues_.size();++j)if(owned_event_queues_[j]&&owned_event_queues_[j]->id==id){++detach[j];found=true;break;}
            if(!found)return Stop::model_limit;
        }
        for(std::size_t j=0;j<detach.size();++j)if(detach[j]&&(!owned_event_queues_[j] || owned_event_queues_[j]->ports<detach[j]))return Stop::model_limit;
        for(std::size_t j=0;j<detach.size();++j)if(detach[j])owned_event_queues_[j]->ports-=detach[j];
        for(unsigned i=0;i<group.count;++i)spu_thread_references_[i]->user_event_connections[port]=0;
    }else return Stop::model_limit;
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::connect_spu_group_exception_queue(std::uint64_t number,Ppu& p,Memory& m) noexcept {
    // Public PSL1GHT raw185/186, SPU_THREAD_GROUP_EVENT_EXCEPTION (2).
    // Only the distinct owned dormant group-to-PPU-queue connection. No
    // exception producer, delivery, scheduler, or privileged interrupt.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !spu_group_reference_ || !spu_image_reference_ || !valid_spu_user_event_connections())return Stop::model_limit;
    auto& group=*spu_group_reference_;
    if(p.gpr[3]!=group.id || group.started || !group.count || group.initialized_threads!=group.count ||
       group.count>spu_thread_references_.size() || m.spu_group_context_backing().size()!=group.context_bytes)return Stop::model_limit;
    for(std::size_t i=0;i<spu_thread_references_.size();++i){
        const auto& t=spu_thread_references_[i];
        if(running_spu_references_[i])return Stop::model_limit;
        if(i>=group.count){if(t)return Stop::model_limit;continue;}
        if(!t || !t->context || t->slot!=i || t->group_id!=group.id || t->image_id!=spu_image_reference_->id)return Stop::model_limit;
    }
    const auto type=number==185?p.gpr[5]:p.gpr[4];
    if(type!=2)return Stop::model_limit;
    if(number==185){
        if(group.exception_queue_id)return Stop::model_limit;
        for(auto& q:owned_event_queues_)if(q&&q->id==p.gpr[4]){
            if(q->type!=1 || q->pending || q->waiters || q->group_exception_refs || q->storage.size()!=q->capacity)return Stop::model_limit;
            group.exception_queue_id=q->id;++q->group_exception_refs;p.gpr[3]=0;return Stop::running;
        }
    }else if(number==186){
        if(!group.exception_queue_id)return Stop::model_limit;
        for(auto& q:owned_event_queues_)if(q&&q->id==group.exception_queue_id){
            if(q->type!=1 || q->pending || q->waiters || q->group_exception_refs!=1 || q->storage.size()!=q->capacity)return Stop::model_limit;
            group.exception_queue_id=0;--q->group_exception_refs;p.gpr[3]=0;return Stop::running;
        }
    }
    return Stop::model_limit;
}
Stop Lv2Process::start_spu_group(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_group_reference_ || !spu_image_reference_ ||
       p.gpr[3]!=spu_group_reference_->id || spu_group_reference_->started ||
       spu_group_reference_->exception_queue_id || // exception delivery is outside this dormant profile
       spu_group_reference_->initialized_threads!=spu_group_reference_->count ||
       m.spu_group_context_backing().size()!=spu_group_reference_->context_bytes || !valid_spu_user_event_connections())return Stop::model_limit;
    // Parameter-only MFC reference needs genuine first owned RW mapping.
    // No implicit command issue or transfer from admitting these latches.
    if(spu_owned_mapped_dma_setup_reference_enabled_){
        constexpr auto base=Memory::mmapper_map_base,size=Memory::mmapper_object_bytes;
        if(mmapper_teardown_started_ || rsx_context_ || second_mmapper_object_ || m.second_mmapper_backing_size() ||
           !mmapper_address_reservation_ || mmapper_address_reservation_->base!=base || mmapper_address_reservation_->size!=0x10000000 ||
           !mmapper_memory_object_ || mmapper_memory_object_->id!=0x08000001 || mmapper_memory_object_->size!=size ||
           mmapper_memory_object_->alignment!=size || mmapper_memory_object_->flags!=0x400 || !m.owned_first_mmapper_range(base,size))return Stop::model_limit;
    }
    // The open reference initializes its loader in low LS before deploying
    // the image. Only images that overwrite the whole bounded 0..0x300
    // loader footprint can use this path without fabricating loader code.
    bool low_image=false;
    for(unsigned i=0;i<spu_image_reference_->segment_count;++i){const auto& seg=spu_image_reference_->segments[i];
        if(seg.type==1&&!seg.ls&&seg.size>=0x300){low_image=true;break;}}
    if(!low_image)return Stop::model_limit;
    std::uint32_t count=0;
    for(std::size_t i=0;i<spu_thread_references_.size();++i){
        if(running_spu_references_[i])return Stop::model_limit;
        if(auto& t=spu_thread_references_[i]){
            if(!t->context||t->group_id!=spu_group_reference_->id||t->image_id!=spu_image_reference_->id||
               t->slot!=i||i>=spu_group_reference_->count||t->entry!=spu_image_reference_->entry||
               (t->option && !(t->option==2 && spu_group_decrementer_sync_reference_enabled_ && p.timebase_reference()))||t->signal_config>3)return Stop::model_limit;
            if(spu_owned_mapped_dma_setup_reference_enabled_&&t->option)return Stop::model_limit; // no untested timer/DMA composition
            // Retain zero-only admission by default. The separate argument
            // reference admits four validated snapshots, not guest pointers.
            if(!spu_group_start_arguments_reference_enabled_ &&
               std::any_of(t->arguments.begin(),t->arguments.end(),[](auto arg){return arg!=0;}))return Stop::model_limit;
            ++count;
        }
    }
    if(count!=spu_group_reference_->count)return Stop::model_limit;
    std::array<std::optional<Lv2RunningSpuReference>,6> staged{};
    try {
        for(std::size_t i=0;i<spu_thread_references_.size();++i)if(auto& t=spu_thread_references_[i]){
            auto active=std::make_unique<Spu>(*t->context);
            active->gpr.fill({});active->gpr[1]={0x3fff0u,0,0,0};active->pc=t->entry;
            // IBM SPU ABI1.9: r3..r6, preferred architectural bytes 0..7.
            // The unused half is undefined by ABI, zero-filled in this
            // explicit reference. All members staged before group commit.
            if(spu_group_start_arguments_reference_enabled_)
                for(std::size_t a=0;a<t->arguments.size();++a){const auto scalar=t->arguments[a];
                    active->gpr[3+a]={static_cast<std::uint32_t>(scalar>>32),static_cast<std::uint32_t>(scalar),0,0};}

            std::unique_ptr<MfcChannels> signal_channels;
            if(t->option==2){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},p.timebase_reference());
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},p.timebase_reference());
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_sync_putf_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaSyncPutfProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaSyncPutfProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_response_put_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaResponsePutProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaResponsePutProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_return_put_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaReturnPutProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaReturnPutProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_second_get_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaSecondGetProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaSecondGetProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_tag_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaTagProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaTagProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_get_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaGetProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaGetProfile{});
                else return Stop::model_limit;
            }else if(spu_owned_mapped_dma_setup_reference_enabled_){
                if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config},OwnedMappedDmaSetupProfile{});
                else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config},OwnedMappedDmaSetupProfile{});
                else return Stop::model_limit;
            }else if(spu_user_event_mailbox_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalUserEventMailboxProfile{t->signal_config});
            else if(spu_signal_wait_reference_enabled_)signal_channels=std::make_unique<MfcChannels>(m,*active,SignalNotificationProfile{t->signal_config});
            staged[i].emplace(Lv2RunningSpuReference{std::move(active),0,{},std::move(signal_channels),{},0,0,{},{},0,{}});
        }
    } catch(const std::bad_alloc&) {return Stop::model_limit;}
    // All allocations and state checks before committing the transition.
    // Transfer the bounded private LS ownership to actual runnable contexts.
    running_spu_references_=std::move(staged);
    for(auto& t:spu_thread_references_)if(t)t->context.reset();
    next_running_spu_=0;spu_group_reference_->started=true;p.gpr[3]=0;return Stop::running;
}
bool Lv2Process::route_spu_user_event(std::size_t index,Lv2RunningSpuReference& active) noexcept {
    // The guest already retired its actual WRCH30. Admit exactly the secure
    // user-event two-word protocol from the live thread's owned mailboxes.
    if(!spu_user_event_mailbox_reference_enabled_ || !active.signal_channels || index>=spu_thread_references_.size() ||
       !spu_thread_references_[index] || !spu_group_reference_ || !valid_spu_user_event_connections())return false;
    const auto& thread=*spu_thread_references_[index];auto& channels=*active.signal_channels;
    if(thread.group_id!=spu_group_reference_->id || channels.inbound_capacity()!=4u || channels.outbound_capacity()!=1u ||
       channels.interrupt_outbound_capacity()!=1u || channels.inbound_count()!=0u || channels.outbound_count()!=1u ||
       channels.interrupt_outbound_count()!=1u || channels.fault())return false;
    const auto data=channels.host_peek_outbound(),interrupt=channels.host_peek_interrupt_outbound();
    const auto irq=channels.host_class2_mailbox_state();
    if(!data||!interrupt||!irq||!irq->status||irq->mask||irq->request_issued||irq->request_count)return false;
    const auto port=*interrupt>>24;
    if(port>=thread.user_event_connections.size())return false; // secure user send only, not throw/system commands
    const auto queue_id=thread.user_event_connections[port];if(!queue_id)return false;
    for(auto& q:owned_event_queues_)if(q&&q->id==queue_id){
        if(q->type!=1 || !q->ports || q->waiters || q->storage.size()!=q->capacity || q->pending>=q->capacity)return false;
        // Preflight entire bounded record + receiver capacity before mutation.
        // Fixed storage, serialized queue/mailbox owner; ACK0 is the result
        // of a successful real queue enqueue, not an invented producer.
        q->storage[q->pending++]={0xffffffff53505501ull,thread.id,(std::uint64_t{port}<<32)|(*interrupt&0xffffffu),*data};
        const auto drained_data=channels.host_read_outbound();
        const auto drained_interrupt=channels.host_read_interrupt_outbound();
        const auto cleared=channels.host_write_class2_mailbox_status(true);
        const auto ack=channels.host_write_inbound(0);
        // Validated one-word queues/empty inbound make these operations infallible
        // in this serialized model. No host IRQ mask or delivery is involved.
        if(drained_data!=data||drained_interrupt!=interrupt||!cleared||ack!=InboundWriteStatus::accepted)return false;
        ++active.user_events_admitted;return true;
    }
    return false;
}
bool Lv2Process::finish_spu_thread(std::size_t index,Lv2RunningSpuReference& active,const Result& stopped) noexcept {
    // Only the actual SDK thread-exit STOP (0x102) with a genuine queued
    // outbound status word is an admitted exit. STOP alone is not success.
    if(!spu_thread_exit_reference_enabled_ || stopped.reason!=Stop::signal || stopped.detail!=0x102 ||
       !spu_group_reference_ || !spu_group_reference_->started || spu_group_reference_->completed ||
       index>=spu_thread_references_.size() || !spu_thread_references_[index] || !active.context || !active.signal_channels ||
       active.thread_exit_status || active.stop || active.signal_wait || active.mailbox_wait || active.decrementer_wait ||
       spu_thread_references_[index]->group_id!=spu_group_reference_->id || !valid_spu_user_event_connections() ||
       active.signal_channels->outbound_count()!=1u || active.signal_channels->interrupt_outbound_count()!=0u ||
       active.signal_channels->inbound_count()!=0u || active.signal_channels->fault() ||
       spu_group_reference_->exited_threads>=spu_group_reference_->count)return false;
    const auto status=active.signal_channels->host_peek_outbound();if(!status)return false;
    // All ownership and pending-state checks before consuming the actual word.
    // No join, group destruction, queue removal or fabricated PPU wake here.
    const auto consumed=active.signal_channels->host_read_outbound();if(consumed!=status)return false;
    active.thread_exit_status=status;active.stop=stopped;++spu_group_reference_->exited_threads;
    if(spu_group_reference_->exited_threads==spu_group_reference_->count)spu_group_reference_->completed=true;
    return true;
}
Stop Lv2Process::join_completed_spu_group(Ppu& p,Memory& m) noexcept {
    const auto id=p.gpr[3],cause=p.gpr[4],status=p.gpr[5],sp=p.gpr[1];
    // Completed-only normal join. No wait completion or success from a
    // running/partially exited group and no recycling of a consumed join.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_group_reference_ ||
       id!=spu_group_reference_->id || !spu_group_reference_->started || !spu_group_reference_->completed ||
       spu_group_reference_->joined || spu_group_reference_->exited_threads!=spu_group_reference_->count ||
       ((cause|status)&3) || cause==status || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 ||
       cause<sp+0x30 || status<sp+0x30 || cause>Memory::stack_end-4 || status>Memory::stack_end-4 ||
       m.data_prefix(cause,4,true)!=4 || m.data_prefix(status,4,true)!=4)return Stop::model_limit;
    std::uint32_t finished=0;
    for(std::size_t i=0;i<running_spu_references_.size();++i)if(const auto& active=running_spu_references_[i];active){
        if(!spu_thread_references_[i]||spu_thread_references_[i]->group_id!=id||!active->thread_exit_status||
           !active->stop||active->stop->reason!=Stop::signal||active->stop->detail!=0x102)return Stop::model_limit;
        ++finished;
    }
    if(finished!=spu_group_reference_->count)return Stop::model_limit;
    // Normal individual exits preserve the group's initialized status (0);
    // per-member outbound statuses remain owned separately. Only this real
    // all-threads-exit cause is admitted, not group terminate/group-exit.
    constexpr std::uint32_t all_threads_exit=2;
    const auto group_status=spu_group_reference_->group_exit_status;
    m.write(cause,4,all_threads_exit);m.write(status,4,group_status);
    p.gpr[3]=0;p.gpr[4]=all_threads_exit;p.gpr[5]=group_status;spu_group_reference_->joined=true;return Stop::running;
}
bool Lv2Process::service_spu_group_execution() noexcept {
    if(!spu_group_reference_ || !spu_group_reference_->started)return true;
    // Before any member executes, all live synchronized contexts observe
    // the same explicit PPU owner. Preflight every context before updating
    // its local DEC latch. No per-instruction tick or hidden timer wake.
    if(spu_group_decrementer_sync_reference_enabled_){
        const auto owner=main_cpu_?main_cpu_->timebase_reference():nullptr;
        for(std::size_t i=0;i<running_spu_references_.size();++i)if(const auto& active=running_spu_references_[i];active){
            const auto& thread=spu_thread_references_[i];if(!thread)return false;
            const bool sync=thread->option==2;
            const auto actual_owner=active->signal_channels?active->signal_channels->shared_decrementer_timebase():nullptr;
            if(sync){const auto d=active->signal_channels?active->signal_channels->decrementer_state():std::nullopt;
                if(!owner||actual_owner!=owner||!d||d->tick>owner->tick())return false;
            }else if(actual_owner)return false;
        }
        for(auto& active:running_spu_references_)if(active && !active->stop && active->signal_channels && active->signal_channels->shared_decrementer_timebase())
            if(!active->signal_channels->synchronize_shared_decrementer_timebase())return false;
    }
    // Explicit deterministic cooperative model, one actual SPU CPU step per
    // PPU instruction opportunity, round-robin among owned initialized slots.
    // Signal-only opt-in blocks without retiring an empty RDCH, allowing the
    // real PPU to progress until it actually writes the corresponding SNR.
    bool found=false;
    for(std::size_t n=0;n<running_spu_references_.size();++n){
        const auto i=(next_running_spu_+n)%running_spu_references_.size();
        auto& current=running_spu_references_[i];if(!current)continue;
        found=true;
        if(!current->context)return false;
        if(current->thread_exit_status){
            if(!current->stop || current->stop->reason!=Stop::signal || current->stop->detail!=0x102)return false;
            continue; // real completed member, never run it again
        }
        if(current->stop)return false;
        if(current->signal_wait){
            const auto ch=current->signal_wait->detail;
            if(!current->signal_channels || (ch!=3&&ch!=4))return false;
            if(current->signal_channels->signal_count(ch-3)!=1u)continue;
        }
        if(current->decrementer_wait){
            const auto d=current->signal_channels?current->signal_channels->decrementer_state():std::nullopt;
            if(!current->signal_channels || !current->signal_channels->shared_decrementer_timebase() || !d || current->decrementer_wait->detail!=0)return false;
            if(!d->event_count)continue;
        }
        if(current->mailbox_wait){
            if(!spu_user_event_mailbox_reference_enabled_||!current->signal_channels)return false;
            const auto ch=current->mailbox_wait->detail;
            if(ch==29){if(current->signal_channels->inbound_count()==0u)continue;}
            else if(ch==28){if(current->signal_channels->outbound_count()==current->signal_channels->outbound_capacity())continue;}
            else if(ch==30){if(current->signal_channels->interrupt_outbound_count()==current->signal_channels->interrupt_outbound_capacity())continue;}
            else return false;
        }
        const auto pc=current->context->pc;
        std::uint32_t opcode=0;const bool fetched=current->context->local.fetch32(pc,opcode);
        // A mapped guest data return is authorized only at the actual PUT
        // instruction, against the current process owner and registered live
        // control spans. Shared array memory is not host or control memory.
        if(spu_owned_mapped_dma_return_put_reference_enabled_&&current->signal_channels&&fetched&&
           (opcode>>21)==0x10du&&((opcode>>7)&127u)==21u&&(current->context->gpr[opcode&127u][0]==0x20u ||
            (spu_owned_mapped_dma_sync_putf_reference_enabled_&&current->context->gpr[opcode&127u][0]==0x22u))){
            constexpr auto base=Memory::mmapper_map_base,size=Memory::mmapper_object_bytes;
            if(!main_memory_||mmapper_teardown_started_||rsx_context_||second_mmapper_object_||main_memory_->second_mmapper_backing_size()||
               !mmapper_address_reservation_||mmapper_address_reservation_->base!=base||mmapper_address_reservation_->size!=0x10000000||
               !mmapper_memory_object_||mmapper_memory_object_->id!=0x08000001||mmapper_memory_object_->size!=size||
               mmapper_memory_object_->alignment!=size||mmapper_memory_object_->flags!=0x400||!main_memory_->owned_first_mmapper_range(base,size))return false;
            const bool sync=current->context->gpr[opcode&127u][0]==0x22u;
            const bool response=!sync&&spu_owned_mapped_dma_response_put_reference_enabled_&&current->signal_channels->counters().puts==1;
            const auto& owner=spu_thread_references_[i];
            // Only admit the current thread's source-defined structure field;
            // never cut a hole in the control spans of any other owner.
            if((response||sync)&&(!owner||!owner->mapped_id_output||*owner->mapped_id_output!=owner->arguments[0]||
                         !main_memory_->owned_first_mmapper_range(owner->arguments[0],32)))return false;
            std::array<MfcProtectedGuestSpan,lwmutex_limit+64+6*4+1> spans{};std::size_t count=0;
            for(const auto& q:lwmutex_queues())spans[count++]={q.control,24};
            for(std::size_t k=0;k<sparse_spinlock_count_;++k)spans[count++]={sparse_spinlocks_[k].address,4};
            for(std::size_t k=0;k<spu_thread_references_.size();++k)if(const auto& t=spu_thread_references_[k];t){
                if(t->mapped_id_output)spans[count++]={*t->mapped_id_output,4};
                if(main_memory_->owned_first_mmapper_range(t->arguments[0],32)){
                    if(response&&k==i){spans[count++]={t->arguments[0],16};spans[count++]={t->arguments[0]+20,12};}
                    else if(sync&&k==i){spans[count++]={t->arguments[0],12};spans[count++]={t->arguments[0]+16,16};}
                    else spans[count++]={t->arguments[0],32};
                }
                if(k!=i&&running_spu_references_[k]&&running_spu_references_[k]->signal_channels)
                    for(const auto& span:running_spu_references_[k]->signal_channels->owned_mapped_read_spans())if(span)spans[count++]={span->ea,span->bytes};
            }
            // Refusal leaves no authorization; channel decoder will stop at
            // the actual unadmitted command without changing guest data.
            const auto guard=std::span<const MfcProtectedGuestSpan>(spans).first(count);
            if(sync)(void)current->signal_channels->authorize_owned_mapped_sync_putf(owner->arguments[0],guard);
            else if(response)(void)current->signal_channels->authorize_owned_mapped_response_put(owner->arguments[0],guard);
            else (void)current->signal_channels->authorize_owned_mapped_return_put(guard);
        }
        auto result=current->signal_channels?current->signal_channels->run(1):current->context->step();
        current->retired+=result.retired;
        if(current->context->sfx_reserved_input_experimental_used())spu_sfx_reserved_input_experimental_used_=true;
        next_running_spu_=(i+1)%running_spu_references_.size();
        if(result.reason==Stop::channel_wait && !result.retired && current->signal_channels && (result.detail==3||result.detail==4)){
            current->signal_wait=result;return true;
        }
        if(result.reason==Stop::channel_wait&&!result.retired&&result.detail==0&&current->signal_channels&&current->signal_channels->shared_decrementer_timebase()){
            current->decrementer_wait=result;return true;
        }
        if(result.reason==Stop::channel_wait&&!result.retired&&spu_user_event_mailbox_reference_enabled_&&current->signal_channels&&
           (result.detail==28||result.detail==29||result.detail==30)){
            current->mailbox_wait=result;return true;
        }
        if(result.reason==Stop::running || (current->signal_channels&&result.reason==Stop::budget&&result.retired==1)){
            if(current->signal_channels&&fetched&&(opcode>>21)==0x00d && (((opcode>>7)&127u)==3||((opcode>>7)&127u)==4))++current->signal_reads;
            current->signal_wait.reset();current->mailbox_wait.reset();current->decrementer_wait.reset();
            if(spu_user_event_mailbox_reference_enabled_&&current->signal_channels&&fetched&&(opcode>>21)==0x10d&&((opcode>>7)&127u)==30){
                // The actual guest word is present but no event or ACK may be
                // fabricated on an invalid/unowned/full route. Preserve both
                // mailbox words and stop explicitly for those out-of-model cases.
                if(!route_spu_user_event(i,*current)){
                    current->stop=Result{Stop::model_limit,current->retired,pc,opcode,30};return false;
                }
            }
            return true;
        }
        result.retired=current->retired;
        if(result.reason==Stop::signal&&result.detail==0x102&&finish_spu_thread(i,*current,result))return true;
        current->stop=result;return false;
    }
    // All owned SPUs may be blocked on genuine empty notifications/events. PPU still runnable.
    return found;
}
Stop Lv2Process::write_spu_thread_signal(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !spu_group_reference_ || !spu_group_reference_->started || p.gpr[4]>1 || p.gpr[5]>UINT32_MAX)return Stop::model_limit;
    for(std::size_t i=0;i<spu_thread_references_.size();++i)if(const auto& t=spu_thread_references_[i];t&&t->id==p.gpr[3]){
        auto& active=running_spu_references_[i];
        if(t->group_id!=spu_group_reference_->id||!active||!active->context||active->stop||!active->signal_channels||
           !active->signal_channels->host_write_signal(static_cast<unsigned>(p.gpr[4]),static_cast<std::uint32_t>(p.gpr[5])))return Stop::model_limit;
        ++active->signal_writes;p.gpr[3]=0;return Stop::running;
    }
    return Stop::model_limit;
}
bool Lv2Process::has_owned_event_queue_id(std::uint64_t id) const noexcept {
    for(const auto& q:owned_event_queues_)if(q && q->id==id)return true;
    return false;
}
bool Lv2Process::valid_owned_local_event_ports() const noexcept {
    std::array<std::uint32_t,owned_event_queue_limit_> links{};
    for(std::size_t i=0;i<owned_local_event_ports_.size();++i)if(const auto& port=owned_local_event_ports_[i]){
        if(!owned_local_event_port_reference_enabled_ || port->id<0x0e010000u || port->id>=owned_local_event_port_next_id_)return false;
        for(std::size_t j=0;j<i;++j)if(owned_local_event_ports_[j]&&owned_local_event_ports_[j]->id==port->id)return false;
        if(!port->queue_id)continue;
        bool found=false;
        for(std::size_t j=0;j<owned_event_queues_.size();++j)if(const auto& q=owned_event_queues_[j];q&&q->id==port->queue_id){
            if(found || q->type!=1)return false;
            ++links[j];found=true;
        }
        if(!found)return false;
    }
    for(std::size_t i=0;i<links.size();++i)if(owned_event_queues_[i]&&owned_event_queues_[i]->local_port_refs!=links[i])return false;
    return true;
}
Stop Lv2Process::owned_local_event_port_syscall(std::uint64_t n,Ppu& p,Memory& m) noexcept {
    // Public raw134..138 local-port ABI. Bounded same-process PPU queue,
    // no waiter transfer, IPC, SPU receive wake, or callback simulation.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       !valid_owned_local_event_ports())return Stop::model_limit;
    constexpr std::uint32_t esrch=0x80010005u,ebusy=0x8001000au,eisconn=0x80010015u,enotconn=0x80010016u;
    const auto ret=[&](std::uint32_t code){p.gpr[3]=signed_result(code);return Stop::running;};
    if(n==134){
        const auto out=p.gpr[3],type=p.gpr[4],sp=p.gpr[1];
        // Nonlocal types and exhausted model capacity are explicit limits,
        // not an invented platform-wide port count or error behavior.
        if(type!=1 || owned_local_event_port_next_id_>0x0e0100ffu || (out&3) ||
           sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || out<sp+0x30 ||
           out>Memory::stack_end-4 || m.data_prefix(out,4,true)!=4)return Stop::model_limit;
        for(auto& slot:owned_local_event_ports_)if(!slot){
            const auto id=owned_local_event_port_next_id_++;
            slot=Lv2OwnedLocalEventPort{id,0,p.gpr[5]};m.write(out,4,id);return ret(0);
        }
        return Stop::model_limit;
    }
    // Never silently truncate non-canonical ABI IDs to owned objects.
    if(p.gpr[3]>UINT32_MAX || (n==136 && p.gpr[4]>UINT32_MAX))return Stop::model_limit;
    for(auto& port:owned_local_event_ports_)if(port&&port->id==p.gpr[3]){
        if(n==135){
            if(port->queue_id)return ret(eisconn);
            port.reset();return ret(0);
        }
        if(n==136){
            for(auto& q:owned_event_queues_)if(q&&q->id==p.gpr[4]){
                // Connecting to an SPU queue needs unmodeled receiver semantics.
                if(q->type!=1 || q->waiters || q->pending>q->capacity || q->storage.size()!=q->capacity)return Stop::model_limit;
                if(port->queue_id)return ret(eisconn);
                if(q->local_port_refs>=owned_local_event_ports_.size())return Stop::model_limit;
                port->queue_id=q->id;++q->local_port_refs;return ret(0);
            }
            return ret(esrch);
        }
        if(n!=137&&n!=138)return Stop::model_limit;
        if(!port->queue_id)return ret(enotconn);
        for(auto& q:owned_event_queues_)if(q&&q->id==port->queue_id){
            if(q->type!=1 || !q->local_port_refs || q->waiters || q->pending>q->capacity || q->storage.size()!=q->capacity)return Stop::model_limit;
            if(n==137){
                port->queue_id=0;--q->local_port_refs;return ret(0);
            }
            if(q->pending==q->capacity)return ret(ebusy);
            if(q->storage[q->pending]!=Lv2OwnedEventQueueReference::Event{})return Stop::model_limit;
            const auto source=port->name?port->name:(std::uint64_t{guest_pid}<<32)|port->id;
            q->storage[q->pending++]={source,p.gpr[4],p.gpr[5],p.gpr[6]};return ret(0);
        }
        return Stop::model_limit;
    }
    return ret(esrch);
}
void Lv2Process::close_owned_event_queues() noexcept {
    for(auto& port:owned_local_event_ports_)port.reset();
    for(auto& q:owned_event_queues_)q.reset();
}
Stop Lv2Process::create_owned_event_queue(Ppu& p,Memory& m) noexcept {
    const auto out=p.gpr[3],attr=p.gpr[4],key=p.gpr[5],size=p.gpr[6],sp=p.gpr[1];
    // Empty kernel-owned queues only; no event producers, receivers, ports,
    // cross-process attachment or scheduler. Nonzero keys retain uniqueness
    // within this modeled single process, zero is local and may repeat.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !size || size>127 ||
       owned_event_queue_next_id_>0x8d0100ffu || ((out|attr)&3) ||
       sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || out<sp+0x30 || out>Memory::stack_end-4 ||
       attr<sp+0x30 || attr>Memory::stack_end-16 || (out<attr+16 && attr<out+4) ||
       m.data_prefix(out,4,true)!=4 || m.data_prefix(attr,16,false)!=16)return Stop::model_limit;
    const auto protocol=m.read(attr,4),type=m.read(attr+4,4);
    if((protocol!=1&&protocol!=2) || (type!=1&&type!=2))return Stop::model_limit;
    std::optional<std::size_t> free;
    for(std::size_t i=0;i<owned_event_queues_.size();++i){
        const auto& existing=owned_event_queues_[i];
        if(existing){if(key&&existing->key==key)return Stop::model_limit;}
        else if(!free)free=i;
    }
    if(!free)return Stop::model_limit;
    Lv2OwnedEventQueueReference staged{owned_event_queue_next_id_,static_cast<std::uint32_t>(protocol),
        static_cast<std::uint32_t>(type),static_cast<std::uint32_t>(size),key,{},{},0,0,0};
    for(unsigned i=0;i<8;++i)staged.name[i]=static_cast<std::uint8_t>(m.read(attr+8+i,1));
    try {staged.storage.resize(static_cast<std::size_t>(size));}catch(const std::bad_alloc&){return Stop::model_limit;}
    // Reserved capacity is real host storage in a bounded kernel object
    // budget. The public reference does not charge user-memory pages here.
    const auto id=staged.id;
    owned_event_queues_[*free].emplace(std::move(staged));++owned_event_queue_next_id_;
    m.write(out,4,id);p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::receive_owned_event(Ppu& p,Memory& m) noexcept {
    const auto id=p.gpr[3],dummy=p.gpr[4],sp=p.gpr[1];
    // Immediate owned PPU FIFO receive only. The raw reference returns
    // event words in r4-r7; the guest SDK wrapper itself copies them.
    // Empty queues are an explicit model boundary, not a fabricated wait.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || !valid_owned_local_event_ports() ||
       (dummy&7) || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || dummy<sp+0x30 ||
       dummy>Memory::stack_end-32 || m.data_prefix(dummy,32,true)!=32)return Stop::model_limit;
    for(auto& q:owned_event_queues_)if(q&&q->id==id){
        if(q->type!=1 || !q->pending || q->pending>q->capacity || q->storage.size()!=q->capacity || q->waiters)return Stop::model_limit;
        const auto event=q->storage[0];
        std::move(q->storage.begin()+1,q->storage.begin()+q->pending,q->storage.begin());
        --q->pending;q->storage[q->pending]={};
        p.gpr[3]=0;for(unsigned i=0;i<4;++i)p.gpr[4+i]=event[i];return Stop::running;
    }
    return Stop::model_limit;
}
Stop Lv2Process::tryreceive_owned_events(Ppu& p,Memory& m) noexcept {
    const auto id=p.gpr[3],out=p.gpr[4],size=p.gpr[5],count=p.gpr[6],sp=p.gpr[1];
    // Entire requested stack output span and independent count validated before any FIFO change.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || id>UINT32_MAX ||
       !valid_owned_local_event_ports() || !valid_spu_group_exception_connection())return Stop::model_limit;
    const auto ret=[&](std::uint32_t rc){p.gpr[3]=signed_result(rc);return Stop::running;};
    for(auto& q:owned_event_queues_)if(q&&q->id==id){
        if(q->type!=1)return ret(invalid);
        if(q->waiters || !q->capacity || q->capacity>127 || q->pending>q->capacity || q->storage.size()!=q->capacity || size>127 ||
           sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || (count&3) || count<sp+0x30 ||
           count>Memory::stack_end-4 || m.data_prefix(count,4,true)!=4)return Stop::model_limit;
        const auto bytes=size*32;
        if(size && ((out&7) || out<sp+0x30 || out>Memory::stack_end-bytes ||
                    m.data_prefix(out,bytes,true)!=bytes || (out<count+4 && count<out+bytes)))return Stop::model_limit;
        const auto actual=std::min<std::uint64_t>(size,q->pending);
        for(std::size_t i=0;i<actual;++i)for(unsigned j=0;j<4;++j)m.write(out+32*i+8*j,8,q->storage[i][j]);
        m.write(count,4,actual);
        if(actual){
            std::move(q->storage.begin()+static_cast<std::ptrdiff_t>(actual),q->storage.begin()+q->pending,q->storage.begin());
            q->pending-=static_cast<std::uint32_t>(actual);
            std::fill(q->storage.begin()+q->pending,q->storage.end(),std::array<std::uint64_t,4>{});
        }
        return ret(0);
    }
    return ret(0x80010005u); // ESRCH
}
Stop Lv2Process::drain_owned_event_queue(Ppu& p,Memory& m) noexcept {
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ || p.gpr[3]>UINT32_MAX ||
       !valid_spu_group_exception_connection() || !valid_owned_local_event_ports())return Stop::model_limit;
    for(auto& q:owned_event_queues_)if(q&&q->id==p.gpr[3]){
        if(q->type!=1 || !q->capacity || q->capacity>127 || q->pending>q->capacity || q->waiters || q->storage.size()!=q->capacity)return Stop::model_limit;
        // Clear only queued payloads; keep owners, links and identifier live.
        std::fill(q->storage.begin(),q->storage.end(),Lv2OwnedEventQueueReference::Event{});q->pending=0;
        p.gpr[3]=0;return Stop::running;
    }
    p.gpr[3]=signed_result(0x80010005u);return Stop::running; // ESRCH
}
Stop Lv2Process::destroy_owned_event_queue(Ppu& p,Memory& m) noexcept {
    const bool force=p.gpr[4]==1&&owned_event_queue_quiescent_cleanup_enabled_;
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || (p.gpr[4]&&!force) || !valid_spu_group_exception_connection() ||
       !valid_owned_local_event_ports() || (force&&(!tls_ready_||p.gpr[3]>UINT32_MAX)))return Stop::model_limit;
    for(auto& q:owned_event_queues_)if(q&&q->id==p.gpr[3]){
        if((!force&&q->pending)||q->ports||q->waiters||q->group_exception_refs||q->local_port_refs||q->storage.size()!=q->capacity)return Stop::model_limit;
        if(force&&(q->type!=1||!q->capacity||q->capacity>127||q->pending>q->capacity))return Stop::model_limit;
        // A quiescent forced destruction owns no live links or waiters. It
        // only discards this queue's bounded storage, never cancels a thread.
        q.reset();p.gpr[3]=0;return Stop::running;
    }
    if(force){p.gpr[3]=signed_result(0x80010005u);return Stop::running;}
    return Stop::model_limit;
}
Stop Lv2Process::initialize_spurs_attribute(Ppu& p,Memory& m) noexcept {
    using Attr=Lv2SpursAttributeReference;
    const auto address=p.gpr[3],revision=p.gpr[4],sdk=p.gpr[5],n=p.gpr[6],spu=p.gpr[7],ppu=p.gpr[8],exit=p.gpr[9],sp=p.gpr[1];
    // This explicit open-reference object is not a SPURS instance. A single
    // guest-owned attribute is admitted; no group/thread or scheduler exists.
    if(!main_priority_ || main_priority_->cpu!=&p || main_priority_->memory!=&m ||
       !tls_ready_ || p.gpr[13]!=CellTls::tp || !m.sparse_initial_tls_active() ||
       !spu_resource_limits_ || spurs_attribute_reference_ || revision!=2 || sdk!=0x330000 || !n ||
       n>spu_resource_limits_->managed_limit || n>spu_resource_limits_->requested_total ||
       spu<16 || spu>255 || ppu>3071 || exit>1 ||
       (address&(Attr::alignment-1)) || sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 ||
       address<sp+0x30 || address>Memory::stack_end-Attr::bytes ||
       m.data_prefix(address,Attr::bytes,true)!=Attr::bytes)return Stop::model_limit;
    // Preflight the full span before any writes. BE fields are the publicly
    // documented reference structure; the entire remaining object is zero.
    for(unsigned i=0;i<Attr::bytes;i+=8)m.write(address+i,8,0);
    m.write(address,4,revision);m.write(address+4,4,sdk);m.write(address+8,4,n);
    m.write(address+12,4,spu);m.write(address+16,4,ppu);m.write(address+20,1,exit);
    spurs_attribute_reference_=Attr{address,static_cast<std::uint32_t>(revision),static_cast<std::uint32_t>(sdk),
        static_cast<std::uint32_t>(n),static_cast<std::uint32_t>(spu),static_cast<std::uint32_t>(ppu),bool(exit)};
    p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::set_spurs_attribute_prefix(Ppu& p,Memory& m) noexcept {
    using Attr=Lv2SpursAttributeReference;
    const auto address=p.gpr[3],source=p.gpr[4],size=p.gpr[5],sp=p.gpr[1];
    if(!main_priority_ || main_priority_->cpu!=&p || main_priority_->memory!=&m ||
       !tls_ready_ || p.gpr[13]!=CellTls::tp || !m.sparse_initial_tls_active() || !spurs_attribute_reference_ ||
       address!=spurs_attribute_reference_->address || spurs_attribute_reference_->prefix_size || size>15 ||
       sp<m.main_stack_begin() || sp>Memory::stack_end-0x30 || address<sp+0x30 || address>Memory::stack_end-Attr::bytes ||
       m.data_prefix(address,Attr::bytes,true)!=Attr::bytes)return Stop::model_limit;
    const auto& a=*spurs_attribute_reference_;
    // Admit the original immutable high sparse source profile only. The copy
    // is length-delimited (not C-string based) and never reads past the input.
    const auto source_bytes=std::max<std::uint64_t>(1,size);
    if(!m.has_sparse_image() || source<Memory::sparse_image_begin || source>Memory::sparse_image_end-source_bytes ||
       m.data_prefix(source,source_bytes,false)!=source_bytes || m.data_prefix(source,source_bytes,true)!=0 ||
       (source<address+Attr::bytes && address<source+source_bytes))return Stop::model_limit;
    const std::array<std::uint32_t,5> fields{a.revision,a.sdk_version,a.n_spus,a.spu_priority,a.ppu_priority};
    for(unsigned i=0;i<fields.size();++i)if(m.read(address+4*i,4)!=fields[i])return Stop::model_limit;
    if(m.read(address+20,1)!=a.exit_if_no_work)return Stop::model_limit;
    for(unsigned i=21;i<Attr::bytes;++i)if(m.read(address+i,1))return Stop::model_limit;
    std::array<std::uint8_t,15> staged{};
    for(unsigned i=0;i<size;++i)staged[i]=static_cast<std::uint8_t>(m.read(source+i,1));
    for(unsigned i=0;i<size;++i)m.write(address+21+i,1,staged[i]);
    m.write(address+36,4,size);
    spurs_attribute_reference_->prefix_size=static_cast<std::uint32_t>(size);
    spurs_attribute_reference_->prefix=staged;p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::dispatch_import(PrxKind kind,Ppu& p,Memory& m) noexcept {
    if (kind==PrxKind::video_resolution) {
        const auto id=static_cast<std::uint32_t>(p.gpr[3]); // guest int parameter
        const auto out=p.gpr[4];
        constexpr auto illegal=0x8002b222u;
        if (!out) { p.gpr[3]=signed_result(illegal); return Stop::running; }
        std::uint32_t width=0, height=0;
        // Exact 2D resolution IDs named by the public PSL1GHT ABI.
        switch(id) {
        case 0: case 3: p.gpr[3]=signed_result(illegal); return Stop::running;
        case 1: width=1920; height=1080; break;
        case 2: width=1280; height=720; break;
        case 4: width=720; height=480; break;
        case 5: width=720; height=576; break;
        case 10: width=1600; height=1080; break;
        case 11: width=1440; height=1080; break;
        case 12: width=1280; height=1080; break;
        case 13: width=960; height=1080; break;
        default: return Stop::model_limit; // do not reject legitimate extension/3D IDs as invalid
        }
        // Two adjacent BE-u16 fields: 2-byte alignment, not an aligned u32 pointer.
        if ((out&1) || m.data_prefix(out,4,true)!=4) return Stop::memory;
        m.write(out,4,(width<<16)|height);
        p.gpr[3]=0; return Stop::running;
    }
    if (kind==PrxKind::process_exit) {
        // Only a single guest process with no pending lifecycle hooks can use
        // this noreturn path. No host exit, unverified callbacks, or guest blr.
        if (main_cpu_!=&p || main_memory_!=&m || exitspawn_descriptors_[0] ||
            exitspawn_descriptors_[1]) return Stop::model_limit;
        if(ram_output_)ram_output_->process_terminated();
        disconnected_pad_io_.reset();
        if(gcm_graphics_handler_)gcm_graphics_handler_->handler.reset();
        if(event_flags_enabled_)close_event_flags();
        m.close_user_pages();
        spu_image_reference_.reset();close_spu_thread_references();spu_group_reference_.reset();close_owned_event_queues();
        close_sparse_owned_semaphores();
        mmapper_memory_object_.reset();
        second_mmapper_object_.reset();
        mmapper_address_reservation_.reset();
        sparse_spinlocks_.fill({});sparse_spinlock_count_=0;
        if(rsx_resources_){m.close_rsx_resources();rsx_handle_=0;rsx_context_.reset();}
        mutexes_.fill({});
        mutex_count_=0;lwconds_.fill({});lwcond_count_=0;
        return Stop::guest_exit;
    }
    if (kind==PrxKind::thread_id) {
        if (main_cpu_!=&p) return Stop::model_limit;
        const auto out=p.gpr[3];
        if ((out&7) || m.data_prefix(out,8,true)!=8) return Stop::memory;
        m.write(out,8,main_thread_id); // sys_ppu_thread_t is a guest big-endian u64
        p.gpr[3]=0;
        return Stop::running;
    }
    if (kind==PrxKind::on_exitspawn || kind==PrxKind::on_Exitspawn) {
        auto& slot=exitspawn_descriptors_[kind==PrxKind::on_exitspawn?0:1];
        const auto desc=p.gpr[3];
        // Reference ABI: first non-null guest pointer wins, with no return value.
        // An occupied slot never consults a replacement, including an invalid one.
        if (slot || !desc) return Stop::running;
        if ((desc&3) || m.data_prefix(desc,8,false)!=8) return Stop::memory;
        const auto entry=m.read(desc,4), toc=m.read(desc+4,4);
        // A TOC can legally be biased outside loaded memory. It is not dereferenced.
        if (!imports_.callback_target(entry) || (toc&3)) return Stop::model_limit;
        slot=static_cast<std::uint32_t>(desc);
        return Stop::running;  // no immediate call, no fabricated return status
    }
    if (kind==PrxKind::lwmutex_lock || kind==PrxKind::lwmutex_unlock || kind==PrxKind::lwmutex_destroy)
        return change_lwmutex(p,m,kind);
    if (kind==PrxKind::lwmutex_create) return create_lwmutex(p,m);
    if (kind==PrxKind::unsupported) return Stop::unhandled_import;
    if (kind==PrxKind::clock) {
        if (clock_us_>static_cast<std::uint64_t>(INT64_MAX)) return Stop::model_limit;
        p.gpr[3]=clock_us_;
        return Stop::running;
    }
    const auto allowance=std::min(libc_call_limit,libc_process_limit-libc_bytes_);
    const auto a=p.gpr[3];
    if (kind==PrxKind::length) {
        if (!m.data_prefix(a,1,false)) return Stop::memory;
        if (!allowance) return Stop::model_limit;
        // Probe one byte of accessibility beyond the budget (without reading it)
        // to distinguish mapped-but-too-long from a missing NUL before a hole.
        const auto available=m.data_prefix(a,allowance+1,false);
        const auto scan=std::min(allowance,available);
        if (const auto end=m.nul_within(a,scan)) {
            libc_bytes_+=*end+1;
            p.gpr[3]=*end;
            return Stop::running;
        }
        return available>allowance?Stop::model_limit:Stop::memory;
    }
    const auto src=p.gpr[4], n=p.gpr[5];
    if (n>allowance) return Stop::model_limit;
    // Even a zero-length call requires valid non-null pointer arguments in this profile.
    const std::uint64_t check=n?n:1;
    if (m.data_prefix(a,check,true)!=check || m.data_prefix(src,check,false)!=check)
        return Stop::memory;
    // Positive ranges are known to fit; unsigned subtraction avoids wraparound.
    if (kind==PrxKind::copy && n && (a>=src?a-src:src-a)<n) return Stop::model_limit;
    if (n && !m.copy_from(a,m,src,n)) return Stop::memory;
    libc_bytes_+=n;
    // The destination is already the original argument/return register r3.
    return Stop::running;
}
bool Lv2Process::prepare_sparse_main_tls(Ppu& p,Memory& m,const ElfResult& image) noexcept {
    static_assert(CellTls::region==Memory::initial_tls_region && CellTls::end==Memory::initial_tls_end &&
        CellTls::data==Memory::initial_tls_data && CellTls::tp==Memory::initial_tls_tp);
    if(main_cpu_ || thread_pair_ || tls_ready_ || !sparse_spinlock_unlock_enabled_ ||
       !image || !tls_ || !image.tls || p.pc!=image.entry || p.gpr[2]!=image.toc || p.gpr[13] ||
       m.main_stack_begin()==Memory::stack_end || p.gpr[1]<m.main_stack_begin() ||
       p.gpr[1]>=Memory::stack_end || m.data_prefix(p.gpr[1],16,true)!=16)return false;
    if(main_priority_query_enabled_){
        if(!image.process_parameters)return false;
        const auto& params=*image.process_parameters;
        if(params.version!=0x9000 || params.sdk_version!=0x192001 || params.primary_prio>3071 ||
           (params.primary_stacksize!=0x10000 && params.primary_stacksize!=Memory::stack_bytes) ||
           params.malloc_pagesize!=0x100000 || m.main_stack_begin()!=Memory::stack_end-params.primary_stacksize)return false;
    }
    const auto& t=*tls_;const auto& e=*image.tls;
    if(t.va!=e.va || t.filesz!=e.filesz || t.memsz!=e.memsz ||
       !m.prepare_sparse_initial_tls(t.va,t.filesz,t.memsz))return false;
    p.gpr[13]=CellTls::tp;
    if(main_priority_query_enabled_)main_priority_=MainPriority{&p,&m,image.process_parameters->primary_prio};
    tls_ready_=true;
    return true;
}
Stop Lv2Process::initialize_main_tls(Ppu& ppu,Memory& memory) noexcept {
    const auto& t=*tls_;
    // Only the original loader-validated main-thread template is supported.
    if(tls_ready_ || ppu.gpr[13] || ppu.gpr[3]!=CellTls::thread ||
       ppu.gpr[4]!=t.va || ppu.gpr[5]!=t.filesz || ppu.gpr[6]!=t.memsz ||
       !t.memsz || t.filesz>t.memsz || t.memsz>CellTls::end-CellTls::data ||
       !memory.covers(CellTls::region,CellTls::end-CellTls::region) ||
       !memory.covers(t.va,t.filesz))return Stop::model_limit;
    if(!memory.copy_from(CellTls::data,memory,t.va,t.filesz))return Stop::memory;
    memory.clear(CellTls::data+t.filesz,t.memsz-t.filesz);
    ppu.gpr[13]=CellTls::tp;tls_ready_=true;return Stop::running;
}

// Only used by the separate pair+events profile. Waiting PC/arguments
// and writable result addresses are revalidated before any wake commit.
bool Lv2Process::validate_pair_flag_wait(std::size_t index,const Ppu& main,const Memory& mem) const noexcept {
    const auto& q=*thread_pair_;
    const auto& opt=q.flag_waits[index];
    if(!opt)return false;
    const auto& w=*opt;const auto& cpu=q.cpu(main,index);
    return cpu.pc==w.pc && cpu.gpr[3]==w.id && cpu.gpr[4]==w.mask &&
           cpu.gpr[5]==w.mode && cpu.gpr[6]==w.out && cpu.gpr[7]==w.timeout &&
           (!w.out || mem.valid_output(w.out,8)) &&
           q.running(index);
}
void Lv2Process::finish_pair_flag_wait(std::size_t index,Ppu& main,Memory& mem,std::uint64_t pattern,std::uint32_t status) noexcept {
    auto& q=*thread_pair_;const auto w=*q.flag_waits[index];
    auto& p=q.cpu(main,index);
    if(w.out)mem.write(w.out,8,pattern);
    p.gpr[3]=signed_result(status);
    q.flag_waits[index].reset();
}
bool Lv2Process::advance_pair_deadline(Ppu& main,Memory& mem) noexcept {
    auto& q=*thread_pair_;
    std::optional<std::uint64_t> next;
    for(const auto& w:q.flag_waits)if(w && w->deadline && (!next || *w->deadline<*next))next=w->deadline;
    for(const auto& w:q.mutex_waits)if(w && w->deadline && (!next || *w->deadline<*next))next=w->deadline;
    for(const auto& w:q.semaphore_waits)if(w && w->deadline && (!next || *w->deadline<*next))next=w->deadline;
    for(const auto& w:q.sleep_waits)if(w && (!next || w->deadline<*next))next=w->deadline;
    if(!next){
        if(thread_pair_flag_waiters())++q.flag_stats.deadlocks;
        if(thread_pair_mutex_waiters())++q.mutex_stats.deadlocks;
        if(semaphore_waiters())++q.semaphore_stats.deadlocks;
        return false;
    }
    if(*next<clock_us_)return false;
    std::array<std::uint64_t,11> actual{};
    // Validate every simultaneously due publication before changing clock,
    // a flag or either sleeping CPU. A refused state never partly completes.
    for(std::size_t i=0;i<q.flag_waits.size();++i){
        const auto& w=q.flag_waits[i];
        if(!w || w->deadline!=next)continue;
        if(!validate_pair_flag_wait(i,main,mem))return false;
        // A pending flag result must not overwrite live mutex words before
        // another simultaneous timeout publishes its validated queue count.
        if(q.multi_mutex && w->out)for(const auto& live:lwmutex_queues())
            if(w->out<live.control+24 && live.control<w->out+8)return false;
        const auto flags=event_flags();const auto f=std::find_if(flags.begin(),flags.end(),[&](const auto& x){return x.id==w->id;});
        if(f==flags.end())return false;
        actual[i]=f->pattern;
    }
    for(std::size_t i=0;i<q.mutex_waits.size();++i){
        const auto& w=q.mutex_waits[i];
        if(w && w->deadline==next){
            if(!validate_pair_mutex_wait(i,main,mem))return false;
            if(q.multi_mutex)for(std::size_t j=0;j<q.mutex_waits.size();++j)
                if(q.mutex_waits[j] && q.mutex_waits[j]->control==w->control &&
                   !validate_pair_mutex_wait(j,main,mem))return false;
        }
    }
    for(std::size_t i=0;i<q.semaphore_waits.size();++i){
        const auto& w=q.semaphore_waits[i];if(!w || w->deadline!=next)continue;
        for(std::size_t j=0;j<q.semaphore_waits.size();++j)
            if(q.semaphore_waits[j] && q.semaphore_waits[j]->id==w->id && !validate_pair_semaphore_wait(j,main))return false;
    }
    // A real sleeping context owns its request; validate every due
    // sleep together with flag and mutex publications before advancing.
    for(std::size_t i=0;i<q.sleep_waits.size();++i){
        const auto& w=q.sleep_waits[i];
        if(!w || w->deadline!=*next)continue;
        const auto& p=q.cpu(main,i);
        if(!q.running(i) || p.pc!=w->pc || p.gpr[3]!=w->seconds || p.gpr[11]!=142)return false;
    }
    clock_us_=*next;
    for(std::size_t i=0;i<q.flag_waits.size();++i){
        const auto& w=q.flag_waits[i];
        if(w && w->deadline==next){
            finish_pair_flag_wait(i,main,mem,actual[i],0x8001000b);
            ++q.flag_stats.timeouts;++event_flag_stats_.timeouts;
        }
    }
    for(std::size_t i=0;i<q.mutex_waits.size();++i){
        const auto& w=q.mutex_waits[i];
        if(w && w->deadline==next){
            auto& p=q.cpu(main,i);
            mem.write(w->control+4,4,q.multi_mutex?mem.read(w->control+4,4)-1:0); // remove only this real sleeping waiter
            p.gpr[3]=signed_result(0x8001000b);
            q.mutex_waits[i].reset();++q.mutex_stats.timeouts;
        }
    }
    for(std::size_t i=0;i<q.semaphore_waits.size();++i){
        const auto& w=q.semaphore_waits[i];if(w && w->deadline==next){
            q.cpu(main,i).gpr[3]=signed_result(0x8001000b);
            q.semaphore_waits[i].reset();++q.semaphore_stats.timeouts;
        }
    }
    for(std::size_t i=0;i<q.sleep_waits.size();++i){
        const auto& w=q.sleep_waits[i];
        if(w && w->deadline==*next){
            q.cpu(main,i).gpr[3]=0;q.sleep_waits[i].reset();++q.sleep_stats.completed;
        }
    }
    return true;
}
bool Lv2Process::validate_pair_semaphore_wait(std::size_t index,const Ppu& main) const noexcept {
    const auto& q=*thread_pair_;const auto& w=q.semaphore_waits[index];
    if(!w || !q.running(index))return false;
    const auto& p=q.cpu(main,index);const auto sems=semaphores();
    const auto it=std::find_if(sems.begin(),sems.end(),[&](const auto& sem){return sem.id==w->id;});
    return it!=sems.end() && it->value==0 && p.pc==w->pc && static_cast<std::uint32_t>(p.gpr[3])==w->id && p.gpr[4]==w->timeout && p.gpr[11]==92;
}
void Lv2Process::close_sparse_owned_semaphores() noexcept {
    sparse_owned_semaphores_.fill({});sparse_owned_semaphore_count_=0;
}
Stop Lv2Process::sparse_owned_semaphore_syscall(std::uint64_t n,Ppu& p,Memory& m) noexcept {
    // No scheduler, waiters, IPC or arbitrary guest pointer permissions.
    if(main_cpu_!=&p || main_memory_!=&m || thread_pair_ || !tls_ready_ ||
       p.gpr[13]!=Memory::initial_tls_tp || !m.sparse_initial_tls_active())return Stop::model_limit;
    const auto ret=[&](std::uint32_t rc){p.gpr[3]=signed_result(rc);return Stop::running;};
    const auto sp=p.gpr[1];
    const auto stack=[&](std::uint64_t a,std::uint64_t bytes,bool write){
        return sp>=m.main_stack_begin() && sp<=Memory::stack_end-0x30 &&
               a>=sp+0x30 && a<=Memory::stack_end-bytes && m.data_prefix(a,bytes,write)==bytes;
    };
    const auto output=[&](std::uint64_t a){
        if(!a || (a&3))return false;
        if(stack(a,4,true))return true;
        // Only this process's genuinely reserved and mapped first RW object.
        const auto size=Memory::mmapper_object_bytes;
        return !mmapper_teardown_started_ && mmapper_address_reservation_ && mmapper_memory_object_ &&
               mmapper_address_reservation_->base==Memory::mmapper_map_base &&
               mmapper_address_reservation_->size==0x10000000u &&
               mmapper_memory_object_->id==0x08000001u && mmapper_memory_object_->size==size &&
               mmapper_memory_object_->alignment==size && mmapper_memory_object_->flags==0x400u &&
               m.mmapper_backing_size()==size && m.owned_first_mmapper_range(a,4);
    };
    if(n==90){
        const auto out=p.gpr[3],attr=p.gpr[4];
        if(!output(out) || (attr&7) || !stack(attr,32,false) ||
           (out<attr+32 && attr<out+4))return Stop::model_limit;
        const auto s32=[](std::uint64_t v){return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(v));};
        const auto initial=s32(p.gpr[5]),maximum=s32(p.gpr[6]);
        if(maximum<=0 || initial<0 || initial>maximum)return ret(invalid);
        const auto protocol=m.read(attr,4),share=m.read(attr+4,4);
        if((protocol!=1 && protocol!=2) || (share!=0x100 && share!=0x200))return ret(invalid);
        if(share!=0x200 || m.read(attr+8,8) || m.read(attr+16,4) ||
           sparse_owned_semaphore_count_==sparse_owned_semaphores_.size() ||
           sparse_owned_semaphore_generation_==0xffffffu)return Stop::model_limit;
        const auto id=0x96000000u+sparse_owned_semaphore_generation_+1u;
        const SemaphoreState staged{id,static_cast<std::uint32_t>(protocol),initial,maximum,m.read(attr+24,8)};
        // All validations precede writes and slot/generation publication.
        m.write(out,4,id);
        sparse_owned_semaphores_[sparse_owned_semaphore_count_++]=staged;
        ++sparse_owned_semaphore_generation_;
        return ret(0);
    }
    if(p.gpr[3]>UINT32_MAX)return Stop::model_limit;
    auto first=sparse_owned_semaphores_.begin();
    auto last=first+static_cast<std::ptrdiff_t>(sparse_owned_semaphore_count_);
    auto it=std::find_if(first,last,[&](const auto& sem){return sem.id==p.gpr[3];});
    if(it==last)return ret(0x80010005u); // ESRCH, stale/foreign ID
    if(n==91){
        *it=sparse_owned_semaphores_[--sparse_owned_semaphore_count_];
        sparse_owned_semaphores_[sparse_owned_semaphore_count_]={};return ret(0);
    }
    if(n==93 || n==94){
        if(!sparse_owned_semaphore_count_ops_enabled_ || it->value<0 || it->value>it->maximum || it->maximum<=0)return Stop::model_limit;
        constexpr std::uint32_t busy=0x8001000a;
        if(n==93){
            if(it->value==0)return ret(busy);
            --it->value;return ret(0);
        }
        const auto count=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(p.gpr[4]));
        if(count<=0)return ret(invalid);
        if(count>it->maximum-it->value)return ret(busy);
        it->value+=count;return ret(0);
    }
    if(n==114){
        if(!output(p.gpr[4]))return Stop::model_limit;
        m.write(p.gpr[4],4,static_cast<std::uint32_t>(it->value));return ret(0);
    }
    return Stop::unhandled_syscall;
}
Stop Lv2Process::pair_semaphore_syscall(std::uint64_t n,Ppu& main,Ppu& p,Memory& mem,std::size_t caller) noexcept {
    auto& q=*thread_pair_;auto& st=q.semaphore_stats;
    const auto ret=[&](std::uint32_t rc){p.gpr[3]=signed_result(rc);return Stop::running;};
    constexpr std::uint32_t esrch=0x80010005,busy=0x8001000a;
    const auto s32=[](std::uint64_t value){return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(value));};
    if(n==90){
        const auto out=p.gpr[3],attr=p.gpr[4];const auto init=s32(p.gpr[5]),max=s32(p.gpr[6]);
        if(!out || !attr || !mem.valid_output(out,4) || (attr&7) || mem.data_prefix(attr,32,false)!=32)return ret(bad_ptr);
        if(max<=0 || init<0 || init>max)return ret(invalid);
        const auto protocol=mem.read(attr,4),share=mem.read(attr+4,4),key=mem.read(attr+8,8),flags=mem.read(attr+16,4);
        const auto name=mem.read(attr+24,8);
        if((protocol!=1 && protocol!=2) || (share!=0x100 && share!=0x200))return ret(invalid);
        if(share!=0x200 || key || flags || q.semaphore_count==q.semaphores.size() || q.semaphore_generation==0xffffff)return Stop::model_limit;
        const auto id=0x96000000u+(++q.semaphore_generation);
        q.semaphores[q.semaphore_count++]={id,static_cast<std::uint32_t>(protocol),init,max,name};
        mem.write(out,4,id);++st.creates;return ret(0);
    }
    const auto id=static_cast<std::uint32_t>(p.gpr[3]);
    auto first=q.semaphores.begin(),last=first+static_cast<std::ptrdiff_t>(q.semaphore_count);
    auto it=std::find_if(first,last,[&](const auto& sem){return sem.id==id;});
    if(it==last)return ret(esrch);
    std::array<std::size_t,11> waiters{};std::size_t count=0;
    for(std::size_t i=0;i<q.context_limit;++i)if(q.semaphore_waits[i] && q.semaphore_waits[i]->id==id){
        if(!validate_pair_semaphore_wait(i,main))return Stop::model_limit;
        waiters[count++]=i;
    }
    if(n==91){
        if(count)return ret(busy);
        *it=q.semaphores[--q.semaphore_count];q.semaphores[q.semaphore_count]={};++st.destroys;return ret(0);
    }
    if(n==114){
        if(!mem.valid_output(p.gpr[4],4))return ret(bad_ptr);
        mem.write(p.gpr[4],4,static_cast<std::uint32_t>(it->value));++st.gets;return ret(0);
    }
    if(n==92 || n==93){
        if(it->value>0){--it->value;++st.acquired;return ret(0);}
        if(n==93){++st.try_busy;return ret(busy);}
        const auto timeout=p.gpr[4];
        if(q.semaphore_waits[caller] || timeout>event_timeout_limit_us || timeout>UINT64_MAX-clock_us_ || q.semaphore_sequence==UINT64_MAX)return Stop::model_limit;
        q.semaphore_waits[caller]=PpuThreadPair::SemaphoreWait{id,p.pc,timeout,++q.semaphore_sequence,timeout?std::optional<std::uint64_t>{clock_us_+timeout}:std::nullopt};
        ++st.enqueued;st.peak_waiters=std::max<std::uint64_t>(st.peak_waiters,count+1);return Stop::running;
    }
    if(n!=94)return Stop::unhandled_syscall;
    const auto amount=s32(p.gpr[4]);if(amount<=0)return ret(invalid);
    // Signed public count plus actual waiter debt, with wide overflow check.
    if(static_cast<std::uint64_t>(amount)>static_cast<std::uint64_t>(it->maximum-it->value)+count){
        ++st.post_busy;st.last_busy_caller=q.id(caller);st.last_busy_amount=static_cast<std::uint64_t>(amount);
        return ret(busy);
    }
    const auto wake=std::min<std::size_t>(count,static_cast<std::size_t>(amount));
    if(wake && count>1){
        if(it->protocol==2 && std::find(waiters.begin(),waiters.begin()+static_cast<std::ptrdiff_t>(count),0)!=waiters.begin()+static_cast<std::ptrdiff_t>(count))return Stop::model_limit;
        const auto before=[&](std::size_t x,std::size_t y){
            if(it->protocol==2 && q.children[x-1].priority!=q.children[y-1].priority)return q.children[x-1].priority<q.children[y-1].priority;
            return q.semaphore_waits[x]->sequence<q.semaphore_waits[y]->sequence;
        };
        std::sort(waiters.begin(),waiters.begin()+static_cast<std::ptrdiff_t>(count),before);
    }
    it->value+=amount-static_cast<std::int32_t>(wake);
    for(std::size_t i=0;i<wake;++i){
        auto index=waiters[i];q.cpu(main,index).gpr[3]=0;q.semaphore_waits[index].reset();
    }
    ++st.posts;st.woken+=wake;st.acquired+=wake;return ret(0);
}
Stop Lv2Process::pair_flag_syscall(std::uint64_t n,Ppu& main,Ppu& p,Memory& mem,std::size_t owner) noexcept {
    auto& q=*thread_pair_;
    if(q.flag_waits[owner])return Stop::model_limit;
    // Create/get/clear have identical process-private semantics. They never
    // manufacture wakeups. The common path validates the process identity.
    if(n==82 || n==139 || n==118)return event_flag_syscall(n,p,mem);
    constexpr std::uint32_t esrch=0x80010005,busy=0x8001000a,perm=0x80010009;
    const auto ret=[&](std::uint32_t code){p.gpr[3]=signed_result(code);return Stop::running;};
    const auto id=p.gpr[3];
    if(id>UINT32_MAX)return Stop::model_limit;
    auto first=event_flags_.begin(),last=first+static_cast<std::ptrdiff_t>(event_flag_count_);
    auto f=std::find_if(first,last,[&](const auto& x){return x.id==id;});
    const auto satisfied=[](std::uint64_t pat,std::uint64_t mask,std::uint32_t mode){
        return (mode&15u)==1?(pat&mask)==mask:(pat&mask)!=0;
    };
    const auto cleared=[](std::uint64_t pat,std::uint64_t mask,std::uint32_t mode){
        if((mode&~15u)==16)return pat&~mask;
        if((mode&~15u)==32)return std::uint64_t{0};
        return pat;
    };
    std::array<std::size_t,11> others{};
    std::size_t count_waiting=0;
    for(std::size_t i=0;i<q.context_limit;++i)
        if(i!=owner && q.flag_waits[i] && q.flag_waits[i]->id==id)
            others[count_waiting++]=i;
    if(q.context_limit<6 && count_waiting>1)return Stop::model_limit;
    const bool waiting=count_waiting!=0;
    if(n==85 || n==86){
        const auto mask=p.gpr[4],out=p.gpr[6];
        if(p.gpr[5]>UINT32_MAX)return Stop::model_limit;
        const auto mode=static_cast<std::uint32_t>(p.gpr[5]);
        if(out && !mem.valid_output(out,8))return ret(bad_ptr);
        const auto error=[&](std::uint32_t code){if(out)mem.write(out,8,0);return ret(code);};
        const auto cond=mode&15u,clear=mode&~15u;
        if((cond!=1 && cond!=2) || (clear!=0 && clear!=16 && clear!=32))return error(invalid);
        if(f==last)return error(esrch);
        if(satisfied(f->pattern,mask,mode)){
            if(out)mem.write(out,8,f->pattern);
            f->pattern=cleared(f->pattern,mask,mode);
            if(n==85)++event_flag_stats_.waits;else ++event_flag_stats_.trywaits;
            return ret(0);
        }
        if(n==86){++event_flag_stats_.trywait_busy;return error(busy);}
        if(f->type==0x10000 && waiting)return error(perm);
        // Keep earlier admission boundaries. Only the six- and seven-
        // context profiles permit ordered multi-wait publication.
        // Old two-CPU deadline-only co-waits remain supported.
        if(q.context_limit>=3 && q.context_limit<6 && waiting)return Stop::model_limit;
        // Ambiguous simultaneous output alias is excluded explicitly rather
        // than inventing a memory ordering. Eight-byte outputs are aligned.
        for(const auto& pending:q.flag_waits)if(out && pending && out==pending->out)return Stop::model_limit;
        const auto timeout=p.gpr[7];
        if(timeout>event_timeout_limit_us || timeout>UINT64_MAX-clock_us_)return Stop::model_limit;
        if(q.flag_sequence==UINT64_MAX)return Stop::model_limit;
        q.flag_waits[owner]=PpuThreadPair::FlagWait{id,mask,out,p.pc,timeout,++q.flag_sequence,mode,
            timeout?std::optional<std::uint64_t>{clock_us_+timeout}:std::nullopt};
        ++q.flag_stats.enqueued;if(timeout)++event_flag_stats_.timed_waits;
        return Stop::running; // retired the sc; scheduler will not run this context
    }
    if(n==132){
        const auto count=p.gpr[4];
        if(count && !mem.valid_output(count,4))return ret(bad_ptr);
        if(f==last){if(count)mem.write(count,4,0);return ret(esrch);}
        for(std::size_t j=0;j<count_waiting;++j){
            const auto idx=others[j];const auto& w=*q.flag_waits[idx];
            if(!validate_pair_flag_wait(idx,main,mem))return Stop::model_limit;
            if(count && w.out && count>=w.out && count-w.out<8)return Stop::model_limit;
        }
        for(std::size_t j=0;j<count_waiting;++j)
            finish_pair_flag_wait(others[j],main,mem,f->pattern,0x80010013);
        q.flag_stats.cancel_woken+=count_waiting;
        if(count)mem.write(count,4,count_waiting);
        ++event_flag_stats_.cancels;return ret(0);
    }
    if(f==last)return ret(esrch);
    if(n==83){
        if(waiting)return ret(busy);
        return event_flag_syscall(n,p,mem);
    }
    if(n==87){
        auto staged_pattern=f->pattern|p.gpr[4];
        // The known guest child priorities are lower-is-higher. FIFO is
        // admission order; ties in priority retain that order. Main's
        // priority is not modeled, so do not guess relative ordering.
        if(f->protocol==2 && count_waiting>1 &&
           std::find(others.begin(),others.begin()+static_cast<std::ptrdiff_t>(count_waiting),0)!=others.begin()+static_cast<std::ptrdiff_t>(count_waiting)){
            for(std::size_t j=0;j<count_waiting;++j){
                const auto& w=*q.flag_waits[others[j]];
                if(satisfied(staged_pattern,w.mask,w.mode))return Stop::model_limit;
            }
            f->pattern=staged_pattern;++event_flag_stats_.sets;return ret(0);
        }
        // Insertion sort over the finite queue (at most ten other PPUs).
        const auto before=[&](std::size_t a,std::size_t b){
            if(f->protocol==2 && a && b && q.children[a-1].priority!=q.children[b-1].priority)
                return q.children[a-1].priority<q.children[b-1].priority;
            return q.flag_waits[a]->sequence<q.flag_waits[b]->sequence;
        };
        for(std::size_t j=1;j<count_waiting;++j){
            auto idx=others[j];auto k=j;
            while(k && before(idx,others[k-1])){others[k]=others[k-1];--k;}
            others[k]=idx;
        }
        std::array<std::uint64_t,11> snapshots{};
        std::array<bool,11> wake{};
        for(std::size_t j=0;j<count_waiting;++j){
            const auto idx=others[j];const auto& w=*q.flag_waits[idx];
            if(!satisfied(staged_pattern,w.mask,w.mode))continue;
            if(!validate_pair_flag_wait(idx,main,mem))return Stop::model_limit;
            wake[j]=true;snapshots[j]=staged_pattern;
            staged_pattern=cleared(staged_pattern,w.mask,w.mode);
        }
        // All waking guest contexts and outputs were validated before
        // publishing any one of them or mutating the shared flag pattern.
        for(std::size_t j=0;j<count_waiting;++j)if(wake[j]){
            finish_pair_flag_wait(others[j],main,mem,snapshots[j],0);
            ++q.flag_stats.set_woken;++event_flag_stats_.waits;
        }
        f->pattern=staged_pattern;
        ++event_flag_stats_.sets;return ret(0);
    }
    return Stop::unhandled_syscall;
}
Stop Lv2Process::capture_tty(Ppu& p,Memory& memory) noexcept {
    const auto channel=p.gpr[3],src=p.gpr[4],n=p.gpr[5],out=p.gpr[6];
    if(channel>15 || n>UINT32_MAX){p.gpr[3]=signed_result(invalid);return Stop::running;}
    // One explicit access route for the owned, CPU-readable mapped object into
    // the process-private TTY byte capture only. No generic HLE output/span,
    // terminal, native filesystem or other external destination gains access.
    const bool mapped_input=tls_owned_lwmutex_operations_enabled_ && memory.mmapper_mapped() && n &&
        src>=Memory::mmapper_map_base && src-Memory::mmapper_map_base<memory.mmapper_backing_size();
    const bool mapped_admitted=mapped_input && mapped_tty_capture_enabled_ && main_cpu_==&p && main_memory_==&memory &&
        !thread_pair_ && tls_ready_ && p.gpr[13]==Memory::initial_tls_tp && mmapper_memory_object_ &&
        channel==1 && n<=memory.mmapper_backing_size()-(src-Memory::mmapper_map_base) && memory.covers(src,n) &&
        out>=memory.main_stack_begin() && out<=Memory::stack_end-4 && memory.valid_output(out,4) && memory.data_prefix(out,4,true)==4;
    if(mapped_input && !mapped_admitted)return Stop::model_limit;
    if(!memory.valid_output(out,4) || (n && !mapped_admitted && memory.data_prefix(src,n,false)!=n)){
        p.gpr[3]=signed_result(bad_ptr);return Stop::running;
    }
    if(n>tty_capacity()-tty_size_)return Stop::model_limit;
    // Read all original bytes before writing *written, even when it aliases
    // src. No host terminal, file, format-string use or partial append.
    const auto count=static_cast<std::size_t>(n);
    auto* const capture=tty_large_capture_?tty_large_capture_.get():tty_capture_.data();
    for(std::size_t i=0;i<count;++i)
        capture[tty_size_+i]={static_cast<std::uint8_t>(channel),static_cast<std::uint8_t>(memory.read(src+i,1))};
    memory.write(out,4,n);tty_size_+=count;p.gpr[3]=0;return Stop::running;
}
Stop Lv2Process::query_or_allocate_memory(std::uint64_t n,Ppu& p,Memory& memory) noexcept {
    if(n==352){
        const auto out=p.gpr[3];
        if((out&3) || memory.data_prefix(out,8,true)!=8)return Stop::memory;
        const auto size=memory.user_memory_size();
        memory.write(out,4,size.total);memory.write(out+4,4,size.available);p.gpr[3]=0;return Stop::running;
    }
    if(n!=348)return Stop::unhandled_syscall;
    const auto size=p.gpr[3],flags=p.gpr[4],out=p.gpr[5];
    const std::uint32_t alignment=flags==0x200?0x10000:((flags==0x400 || flags==0)?0x100000:0);
    std::uint32_t rc=0;
    if(!size)rc=bad_align;
    else if(!alignment)rc=invalid;
    else if(size%alignment)rc=bad_align;
    else if(!memory.valid_output(out,4))rc=bad_ptr;
    else if(const auto addr=memory.allocate_pages(size,alignment))memory.write(out,4,addr);
    else rc=no_mem;
    p.gpr[3]=signed_result(rc);return Stop::running;
}
// A live mutex's guest words must match its registered process object and
// the admitted pending context. Never wake on an invented/copied queue ID.
bool Lv2Process::validate_pair_mutex_wait(std::size_t index,const Ppu& main,const Memory& mem) const noexcept {
    const auto& q=*thread_pair_;
    const auto& opt=q.mutex_waits[index];
    if(!opt)return false;
    const auto& w=*opt;const auto& cpu=q.cpu(main,index);
    if(cpu.pc!=w.pc || cpu.gpr[3]!=w.control || cpu.gpr[4]!=w.timeout ||
       !q.running(index) ||
       mem.data_prefix(w.control,24,true)!=24 || mem.data_prefix(w.control,24,false)!=24)return false;
    const auto queues=lwmutex_queues();const auto live=std::find_if(queues.begin(),queues.end(),[&](const auto& x){
        return x.control==w.control && x.id==w.queue_id;
    });
    if(live==queues.end() || mem.read(w.control+16,4)!=live->id || mem.read(w.control+8,4)!=live->attribute ||
       mem.read(w.control,4)!=w.owner)return false;
    if(!q.multi_mutex && mem.read(w.control+4,4)!=1)return false;
    if(q.multi_mutex){
        if(!q.valid_owner(w.owner) || w.owner==q.id(index))return false;
        std::size_t count=0;
        for(const auto& pending:q.mutex_waits)if(pending && pending->control==w.control){
            if(pending->owner!=w.owner || pending->queue_id!=w.queue_id)return false;
            ++count;
        }
        if(mem.read(w.control+4,4)!=count)return false;
    }
    return !mem.read(w.control+12,4) || (live->attribute&0x10)!=0;
}
bool Lv2Process::pair_mutex_lifecycle_safe(const Memory& mem,std::size_t exiting) const noexcept {
    const auto& q=*thread_pair_;
    constexpr std::uint32_t free_owner=UINT32_MAX;
    for(const auto& live:lwmutex_queues()){
        const auto obj=live.control;
        if(mem.data_prefix(obj,24,true)!=24 || mem.data_prefix(obj,24,false)!=24 ||
           mem.read(obj+16,4)!=live.id || mem.read(obj+8,4)!=live.attribute)return false;
        const auto owner=mem.read(obj,4),waiters=mem.read(obj+4,4),depth=mem.read(obj+12,4);
        if(owner!=free_owner && !q.valid_owner(owner))return false;
        if(depth && (owner==free_owner || !(live.attribute&0x10)))return false;
        std::uint32_t pending=0;
        for(const auto& w:q.mutex_waits)if(w && w->control==obj){
            if(w->owner!=owner || w->queue_id!=live.id)return false;
            ++pending;
        }
        if(waiters!=pending)return false;
        if(exiting){
            if(owner==q.id(exiting))return false;
            // Stack/TLS-backed mutex objects cannot outlive this child.
            if(Memory::worker_address(obj,exiting-1))return false;
        }else if(owner!=free_owner || waiters || depth)return false;
    }
    return true;
}
Stop Lv2Process::pair_lwmutex_import(PrxKind op,Ppu& main,Ppu& p,Memory& mem,std::size_t owner_index) noexcept {
    auto& q=*thread_pair_;
    const std::uint64_t tid=q.id(owner_index);
    if(q.mutex_waits[owner_index])return Stop::model_limit;
    if(op==PrxKind::lwmutex_create){
        const auto before=mutex_count_;const auto outcome=create_lwmutex(p,mem);
        if(outcome==Stop::running && mutex_count_==before+1)++q.mutex_stats.creates;
        return outcome;
    }
    const auto obj=p.gpr[3];
    if((obj&7) || mem.data_prefix(obj,24,false)!=24 || mem.data_prefix(obj,24,true)!=24)return Stop::memory;
    const auto queues=lwmutex_queues();const auto live=std::find_if(queues.begin(),queues.end(),[&](const auto& x){return x.control==obj;});
    constexpr std::uint32_t free_owner=UINT32_MAX,dead_owner=0xfffffffeu;
    const auto ret=[&](std::uint32_t rc){p.gpr[3]=signed_result(rc);return Stop::running;};
    if(live==queues.end()){
        if(mem.read(obj,4)!=dead_owner)return Stop::model_limit;
        return ret(op==PrxKind::lwmutex_unlock?0x80010009:invalid);
    }
    if(mem.read(obj+16,4)!=live->id || mem.read(obj+8,4)!=live->attribute)return Stop::model_limit;
    const auto owner=mem.read(obj,4),waiters=mem.read(obj+4,4),depth=mem.read(obj+12,4);
    std::array<std::size_t,11> others{};
    std::size_t count=0;
    for(std::size_t i=0;i<q.context_limit;++i)if(i!=owner_index && q.mutex_waits[i] && q.mutex_waits[i]->control==obj){
        others[count++]=i;
    }
    if(!q.multi_mutex && count>1)return Stop::model_limit;
    const bool waiting=count!=0;
    const bool recursive=(live->attribute&0x10)!=0;
    if(waiters!=count ||
       (owner!=free_owner && !q.valid_owner(owner)) ||
       (depth && (owner==free_owner || !recursive)) ||
       (waiting && (owner==free_owner || (!q.multi_mutex && owner!=tid))))return Stop::model_limit;
    for(std::size_t j=0;j<count;++j){
        const auto i=others[j];const auto& w=*q.mutex_waits[i];
        if(owner!=w.owner || w.queue_id!=live->id ||
           (q.multi_mutex && !validate_pair_mutex_wait(i,main,mem)))return Stop::model_limit;
    }
    if(op==PrxKind::lwmutex_destroy){
        if(owner!=free_owner || waiters)return ret(0x8001000a);
        const auto idx=static_cast<std::size_t>(live-queues.begin());
        mem.write(obj,4,dead_owner);mutexes_[idx]=mutexes_[--mutex_count_];mutexes_[mutex_count_]={};
        ++q.mutex_stats.destroys;return ret(0);
    }
    if(op==PrxKind::lwmutex_lock){
        if(owner==free_owner){mem.write(obj,4,tid);++q.mutex_stats.locks;return ret(0);}
        if(owner==tid){
            if(!recursive){++q.mutex_stats.owner_errors;return ret(0x80010008);}
            if(depth==UINT32_MAX)return ret(0x80010011);
            mem.write(obj+12,4,depth+1);++q.mutex_stats.locks;return ret(0);
        }
        const auto timeout=p.gpr[4];
        if((!q.multi_mutex && waiters) || timeout>event_timeout_limit_us ||
           timeout>UINT64_MAX-clock_us_ || count>=q.context_limit-1 || q.mutex_sequence==UINT64_MAX)return Stop::model_limit;
        q.mutex_waits[owner_index]=PpuThreadPair::MutexWait{obj,live->id,owner,p.pc,timeout,++q.mutex_sequence,
            timeout?std::optional<std::uint64_t>{clock_us_+timeout}:std::nullopt};
        mem.write(obj+4,4,count+1);++q.mutex_stats.enqueued;
        if(q.multi_mutex)q.multi_mutex_stats.peak_waiters=std::max<std::uint64_t>(q.multi_mutex_stats.peak_waiters,count+1);
        return Stop::running; // leave genuine lock request pending
    }
    if(op!=PrxKind::lwmutex_unlock)return Stop::unhandled_import;
    if(owner!=tid){++q.mutex_stats.owner_errors;return ret(0x80010009);}
    if(depth){mem.write(obj+12,4,depth-1);++q.mutex_stats.unlocks;return ret(0);}
    if(waiting){
        std::size_t selected=others[0];
        if(q.multi_mutex && count>1){
            const auto protocol=live->attribute&15u;
            // Relative priority of the main PPU is not modeled. Do not
            // guess an ordering or mutate any state if it is in this queue.
            if(protocol==2 && std::find(others.begin(),others.begin()+static_cast<std::ptrdiff_t>(count),0)!=others.begin()+static_cast<std::ptrdiff_t>(count))
                return Stop::model_limit;
            const auto before=[&](std::size_t x,std::size_t y){
                if(protocol==2 && q.children[x-1].priority!=q.children[y-1].priority)
                    return q.children[x-1].priority<q.children[y-1].priority;
                return q.mutex_waits[x]->sequence<q.mutex_waits[y]->sequence;
            };
            for(std::size_t j=1;j<count;++j)if(before(others[j],selected))selected=others[j];
        }
        if(!validate_pair_mutex_wait(selected,main,mem))return Stop::model_limit;
        const auto next_tid=q.id(selected);
        // All actual queue/CPU state has been validated. The high-level
        // import transfers owner and decrements count atomically; remaining
        // pending requests retain their sequence/deadline and now name the
        // real new owner. No fake wake or transient reservation.
        mem.write(obj,8,(next_tid<<32)|(count-1));
        for(std::size_t j=0;j<count;++j)if(others[j]!=selected)q.mutex_waits[others[j]]->owner=next_tid;
        q.cpu(main,selected).gpr[3]=0;q.mutex_waits[selected].reset();
        ++q.mutex_stats.transfers;++q.mutex_stats.locks;
        if(q.multi_mutex){
            auto& ms=q.multi_mutex_stats;ms.last_owner=tid;ms.last_woken=next_tid;ms.last_remaining=count-1;
            if(count>1)++ms.partial_transfers;
        }
    }else mem.write(obj,4,free_owner);
    ++q.mutex_stats.unlocks;return ret(0);
}
// Explicitly bounded production profile. The scheduler retires a single
// instruction from each runnable context, then handles its synchronous trap.
// Bounded one-child-per-parent stack/priority class; no host threads or clock.
Lv2Result Lv2Process::run_thread_pair(Ppu& main,Memory& mem,std::uint64_t budget) {
    auto& q=*thread_pair_;
    using Child=PpuThreadPair::Child;
    if(main_cpu_ && (main_cpu_!=&main || main_memory_!=&mem))
        return {{Stop::model_limit,0,main.pc,0}};
    if(terminal_){auto r=*terminal_;r.cpu.retired=0;return r;}
    if(!budget)return {{Stop::budget,0,main.pc,0}};
    if(!main_cpu_){
        main_cpu_=&main;main_memory_=&mem;
        if((q.context_limit==4 && !mem.enable_third_worker_slot()) || (q.context_limit==5 && !mem.enable_fourth_worker_slot()) || (q.context_limit==6 && !mem.enable_fifth_worker_slot()) || (q.context_limit==7 && !mem.enable_sixth_worker_slot()) || (q.context_limit==8 && !mem.enable_seventh_worker_slot()) || (q.context_limit==9 && !mem.enable_eighth_worker_slot()) || (q.context_limit==10 && !mem.enable_ninth_worker_slot()) || (q.context_limit==11 && !mem.enable_tenth_worker_slot()))
            return *(terminal_=Lv2Result{{Stop::model_limit,0,main.pc,0}});
        const auto& t=*tls_;
        if(!mem.covers(t.va,t.filesz) || (t.filesz && mem.data_prefix(t.va,t.filesz,false)!=t.filesz) ||
           !mem.covers(CellTls::region,CellTls::end-CellTls::region) ||
           !mem.covers(Memory::stack_begin,Memory::stack_bytes) ||
           !imports_.callback_target(main.pc))
            return *(terminal_=Lv2Result{{Stop::model_limit,0,main.pc,0}});
        for(std::size_t i=0;i<t.filesz;++i)q.tls_image[i]=static_cast<std::uint8_t>(mem.read(t.va+i,1));
        q.initialized=true;
    }
    std::uint64_t retired=0;
    // Join must publish to memory that survives its particular child's
    // reaping. A nested parent can use its own separate guarded stack.
    const auto valid_join_out=[&](std::uint64_t a,std::size_t target,std::size_t parent){
        if(!mem.valid_output(a,8) || Memory::worker_address(a,target-1))return false;
        // New sibling mode also excludes another child's private mapping,
        // which may be reaped by the same parent independently of target.
        if(q.context_limit>=4)for(std::size_t slot=0;slot<Memory::worker_slots;++slot)
            if(parent!=slot+1 && Memory::worker_address(a,slot))return false;
        return true;
    };
    const auto pending_private_output=[&](std::size_t target){
        for(const auto& w:q.flag_waits)
            if(w && w->out && Memory::worker_address(w->out,target-1))return true;
        return false;
    };
    const auto orphan_zombie=[&](std::size_t target){
        if(!q.zombie_master_exit || target<2 || target>=q.context_limit)return false;
        const auto& child=q.children[target-1];
        return child.parent==1 && child.creator_id==PpuThreadPair::original_id(1) && child.state==Child::exited && child.tls_released &&
               mem.covers(Memory::worker_stack_at(target-1),Memory::worker_stack_bytes) &&
               !mem.covers(Memory::worker_tls_at(target-1),1) &&
               !q.joins[target] && !q.flag_waits[target] && !q.mutex_waits[target] && !q.sleep_waits[target] && !q.semaphore_waits[target];
    };
    const auto join_authorized=[&](std::size_t target,std::size_t caller){
        const auto& child=q.children[target-1];
        return !child.detached && ((child.parent==caller && child.creator_id==q.id(caller)) ||
               (caller==0 && q.master_reaped && orphan_zombie(target)));
    };
    const auto valid_saved_join=[&](std::size_t parent,std::size_t target){
        const auto& j=q.joins[parent];const auto& caller=q.cpu(main,parent);
        return j && j->target==target && join_authorized(target,parent) &&
               q.running(parent) && caller.pc==j->pc && caller.gpr[3]==q.id(target) &&
               caller.gpr[4]==j->out && valid_join_out(j->out,target,parent);
    };
    const auto complete_join=[&](std::size_t parent){
        if(!q.joins[parent])return false;
        const auto join=*q.joins[parent];
        auto& child=q.children[join.target-1];auto& caller=q.cpu(main,parent);
        if(child.state!=Child::exited || !join_authorized(join.target,parent) || !q.running(parent) ||
           caller.pc!=join.pc || caller.gpr[3]!=q.id(join.target) || caller.gpr[4]!=join.out ||
           !valid_join_out(join.out,join.target,parent) ||
           (q.exit_wrapper && pending_private_output(join.target)) ||
           !(child.tls_released?mem.reap_worker_stack(join.target-1):mem.free_worker_thread(join.target-1)))return false;
        mem.write(join.out,8,child.exit_value);caller.gpr[3]=0;child.state=Child::reaped;
        if(join.target==1 && child.tid==PpuThreadPair::original_id(1))q.master_reaped=true;
        if(parent!=child.parent)++q.zombie_stats.orphan_joins;
        if(child.wave_joinable){++q.wave_stats.joined;q.wave_stats.exit_value=child.exit_value;}
        if(child.sequential_joinable){++q.sequential_stats.joined;q.sequential_stats.exit_value=child.exit_value;}
        q.joins[parent].reset();++q.stats.joins;return true;
    };
    while(retired<budget){
        std::size_t current=q.context_limit;
        for(std::size_t offset=0;offset<q.context_limit;++offset){
            const auto idx=(q.next_context+offset)%q.context_limit;
            if(q.running(idx) && !q.joins[idx] && !q.flag_waits[idx] && !q.mutex_waits[idx] && !q.sleep_waits[idx] && !q.semaphore_waits[idx]){
                current=idx;break;
            }
        }
        if(current==q.context_limit){
            if(q.event_queues && advance_pair_deadline(main,mem))continue;
            return *(terminal_=Lv2Result{{Stop::model_limit,retired,main.pc,0}});
        }
        const bool worker=current!=0;q.stats.last_context=current;
        Ppu& p=q.cpu(main,current);
        if(worker){
            const auto stack=Memory::worker_stack_at(current-1);
            if(p.gpr[1]<stack || p.gpr[1]>stack+Memory::worker_stack_bytes-16 || (p.gpr[1]&15))
                return *(terminal_=Lv2Result{{Stop::model_limit,retired,p.pc,0}});
        }
        auto trap=p.step(mem);retired+=trap.retired;
        (current==0?q.stats.main_retired:current==1?q.stats.worker_retired:current==2?q.stats.nested_retired:current==3?q.stats.sibling_retired:current==4?q.stats.third_sibling_retired:current==5?q.stats.fourth_sibling_retired:current==6?q.stats.fifth_sibling_retired:current==7?q.stats.detached_second_retired:current==8?q.stats.detached_third_retired:current==9?q.stats.detached_fourth_retired:q.stats.wave_tail_retired)+=trap.retired;
        if(worker && q.children[current-1].detached)q.reuse_stats.retired+=trap.retired;
        if(worker && q.children[current-1].wave_joinable)q.wave_stats.retired+=trap.retired;
        if(worker && q.children[current-1].sequential_joinable)q.sequential_stats.retired+=trap.retired;
        q.next_context=(current+1)%q.context_limit;trap.retired=retired;
        if(trap.reason==Stop::running)continue;
        if(trap.reason!=Stop::syscall)return *(terminal_=Lv2Result{trap});
        const auto fail=[&](Stop reason,std::uint64_t number=0){
            trap.reason=reason;return *(terminal_=Lv2Result{trap,number});
        };
        if(const auto* imp=imports_.at_trap(trap.pc)){
            ++import_calls_;trap.detail=imp->nid;
            if(imp->initialize_tls() && !worker){
                const auto& t=*tls_;
                // Preserve template provenance even if code modifies the loaded
                // template before the actual TLS initialization import.
                for(std::size_t i=0;i<t.filesz;++i)if(mem.read(t.va+i,1)!=q.tls_image[i])
                    return fail(Stop::model_limit);
                if(const auto outcome=initialize_main_tls(p,mem);outcome!=Stop::running)return fail(outcome);
                mem.clear(CellTls::data-Memory::worker_tls_system,Memory::worker_tls_system);
                continue;
            }
            if(imp->kind()==PrxKind::thread_id){
                if(!mem.valid_output(p.gpr[3],8))return fail(Stop::memory);
                mem.write(p.gpr[3],8,q.id(current));p.gpr[3]=0;++q.stats.identities;
                continue;
            }
            if(imp->library=="sysPrxForUser" && imp->nid==0x24a1ea07){
                const auto out=p.gpr[3],desc=p.gpr[4],arg=p.gpr[5],prio=p.gpr[6],sz=p.gpr[7],flags=p.gpr[8],name=p.gpr[9];
                const auto name_bytes=mem.data_prefix(name,64,false);
                q.last_create=PpuCreateProbe{q.id(current),out,desc,arg,prio,sz,flags,name};
                // Main can create only its master worker. The new profile
                // admits one extra sibling created by that master, never
                // a peer by main or deeper nesting by a descendant.
                std::size_t target=q.context_limit;
                bool reuse=false,wave=false,sequential=false;
                if(!current && q.children[0].state==Child::absent)target=1;
                else if(!current && q.sequential_reuse && q.master_reaped){
                    // Exactly one second main-created joinable in the real
                    // reaped master slot, no children or pending old context.
                    const auto& old=q.children[0];
                    bool pristine=true;
                    for(std::size_t i=1;i<q.children.size();++i)if(q.children[i].state!=Child::absent)pristine=false;
                    const bool slot_reaped=pristine && old.state==Child::reaped && old.tls_released &&
                       !q.joins[1] && !q.flag_waits[1] && !q.mutex_waits[1] && !q.sleep_waits[1] && !q.semaphore_waits[1] &&
                       !mem.covers(Memory::worker_stack_at(0),1) && !mem.covers(Memory::worker_tls_at(0),1);
                    if(flags==1 && !q.sequential_stats.creates && slot_reaped && old.tid==PpuThreadPair::original_id(1)){
                        target=1;sequential=true;
                    }else if(flags==0 && q.semaphore_detached_first && q.sequential_stats.joined==1 &&
                             !q.reuse_stats.creates && slot_reaped && old.tid==0x100000d && old.sequential_joinable){
                        target=1;reuse=true;
                    }else if(flags==0 && q.semaphore_detached_pair && q.sequential_stats.joined==1 &&
                             q.reuse_stats.creates==1 && q.reuse_stats.reaped==0 && pristine &&
                             old.state==Child::runnable && old.detached && old.tid==0x100000e && old.parent==0 &&
                             old.creator_id==q.id(0) && !old.tls_released && q.semaphore_waits[1] &&
                             !q.joins[1] && !q.flag_waits[1] && !q.mutex_waits[1] && !q.sleep_waits[1] &&
                             validate_pair_semaphore_wait(1,main) &&
                             mem.covers(Memory::worker_stack_at(0),Memory::worker_stack_bytes) &&
                             mem.covers(Memory::worker_tls_at(0),1) &&
                             !mem.covers(Memory::worker_stack_at(6),1) && !mem.covers(Memory::worker_tls_at(6),1) &&
                             !Memory::worker_address(out,0) && !Memory::worker_address(desc,0) && !Memory::worker_address(name,0)){
                        // Second detached main creation admitted only while the first
                        // actual worker is on its validated semaphore wait. Keep its
                        // TLS, stack, wait and ID intact, use separate established
                        // guarded second-detached slot, never recycle either generation.
                        target=7;reuse=true;
                    }else if(flags==0 && q.semaphore_detached_trio && q.sequential_stats.joined==1 &&
                             q.reuse_stats.creates==2 && !q.reuse_stats.reaped && q.reuse_stats.last_id==0x100000f &&
                             q.reuse_stats.last_slot==6){
                        bool others_absent=true;
                        for(std::size_t i=1;i<q.children.size();++i)
                            if(i!=6 && q.children[i].state!=Child::absent)others_absent=false;
                        const auto peer_wait=[&](std::size_t index,std::uint64_t id){
                            const auto& c=q.children[index-1];
                            const auto& w=q.semaphore_waits[index];
                            return c.state==Child::runnable && c.detached && c.tid==id && c.parent==0 &&
                                   c.creator_id==q.id(0) && !c.tls_released && w && !w->timeout && !w->deadline &&
                                   !q.joins[index] && !q.flag_waits[index] && !q.mutex_waits[index] && !q.sleep_waits[index] &&
                                   validate_pair_semaphore_wait(index,main) &&
                                   mem.covers(Memory::worker_stack_at(index-1),Memory::worker_stack_bytes) &&
                                   mem.covers(Memory::worker_tls_at(index-1),1) &&
                                   !Memory::worker_address(out,index-1) && !Memory::worker_address(desc,index-1) &&
                                   !Memory::worker_address(name,index-1);
                        };
                        // Only the actual topology of two simultaneous indefinite waits
                        // on the same semaphore admits the third detached worker.
                        // Preserve both peers, their order, and clock; a separate guarded
                        // slot is mandatory, and neither earlier generation is recycled.
                        if(others_absent && peer_wait(1,0x100000e) && peer_wait(7,0x100000f) &&
                           q.semaphore_waits[1]->id==q.semaphore_waits[7]->id &&
                           q.semaphore_waits[1]->sequence<q.semaphore_waits[7]->sequence &&
                           !q.joins[8] && !q.flag_waits[8] && !q.mutex_waits[8] && !q.sleep_waits[8] && !q.semaphore_waits[8] &&
                           !mem.covers(Memory::worker_stack_at(7),1) && !mem.covers(Memory::worker_tls_at(7),1)){
                            target=8;reuse=true;
                        }
                    }else if(flags==1 && q.semaphore_poster_joinable && arg==1 &&
                             q.sequential_stats.joined==1 && q.reuse_stats.creates==3 && !q.reuse_stats.reaped &&
                             q.reuse_stats.last_id==0x1000010 && q.reuse_stats.last_slot==7 && !q.wave_stats.creates){
                        bool others_absent=true;
                        for(std::size_t i=1;i<q.children.size();++i)
                            if(i!=6 && i!=7 && q.children[i].state!=Child::absent)others_absent=false;
                        const auto peer_wait=[&](std::size_t index,std::uint64_t id,std::uint64_t timeout){
                            const auto& c=q.children[index-1];
                            const auto& w=q.semaphore_waits[index];
                            const bool deadline_valid=w && w->timeout==timeout &&
                                (timeout?timeout<=UINT64_MAX-clock_us_ && w->deadline==clock_us_+timeout:!w->deadline);
                            return c.state==Child::runnable && c.detached && c.tid==id && c.parent==0 &&
                                   c.creator_id==q.id(0) && !c.tls_released && deadline_valid &&
                                   !q.joins[index] && !q.flag_waits[index] && !q.mutex_waits[index] && !q.sleep_waits[index] &&
                                   validate_pair_semaphore_wait(index,main) &&
                                   mem.covers(Memory::worker_stack_at(index-1),Memory::worker_stack_bytes) &&
                                   mem.covers(Memory::worker_tls_at(index-1),1) &&
                                   !Memory::worker_address(out,index-1) && !Memory::worker_address(desc,index-1) &&
                                   !Memory::worker_address(name,index-1);
                        };
                        // Original first poster: real joinable main-created worker
                        // only while all three ordered waits are still pending
                        // (two indefinite, third real 900s with no time elapsed).
                        if(others_absent && peer_wait(1,0x100000e,0) && peer_wait(7,0x100000f,0) &&
                           peer_wait(8,0x1000010,900000000) &&
                           q.semaphore_waits[1]->id==q.semaphore_waits[7]->id &&
                           q.semaphore_waits[1]->id==q.semaphore_waits[8]->id &&
                           q.semaphore_waits[1]->sequence<q.semaphore_waits[7]->sequence &&
                           q.semaphore_waits[7]->sequence<q.semaphore_waits[8]->sequence &&
                           !q.joins[10] && !q.flag_waits[10] && !q.mutex_waits[10] && !q.sleep_waits[10] && !q.semaphore_waits[10] &&
                           !mem.covers(Memory::worker_stack_at(9),1) && !mem.covers(Memory::worker_tls_at(9),1)){
                            target=10;wave=true;
                        }
                    }else if(flags==1 && q.semaphore_poster_second && arg==2 &&
                             q.sequential_stats.joined==1 && q.reuse_stats.creates==3 &&
                             q.reuse_stats.reaped==1 && q.reuse_stats.last_reaped_id==0x100000e &&
                             q.reuse_stats.last_reaped_slot==0 && q.wave_stats.creates==1 &&
                             q.wave_stats.joined==1 && q.wave_stats.id==0x1000011 && q.wave_stats.slot==9){
                        bool others_absent=true;
                        for(std::size_t i=1;i<q.children.size();++i)
                            if(i!=6 && i!=7 && i!=9 && q.children[i].state!=Child::absent)others_absent=false;
                        const auto reaped_slot=[&](std::size_t index,std::uint64_t id){
                            const auto& c=q.children[index-1];
                            return c.state==Child::reaped && c.tid==id && c.parent==0 &&
                                   c.creator_id==q.id(0) && c.tls_released && !q.joins[index] &&
                                   !q.flag_waits[index] && !q.mutex_waits[index] && !q.sleep_waits[index] && !q.semaphore_waits[index] &&
                                   !mem.covers(Memory::worker_stack_at(index-1),1) && !mem.covers(Memory::worker_tls_at(index-1),1);
                        };
                        const auto peer_wait=[&](std::size_t index,std::uint64_t id,std::uint64_t timeout){
                            const auto& c=q.children[index-1];
                            const auto& w=q.semaphore_waits[index];
                            // Actual first poster and main sleeps together advanced
                            // exactly three seconds since the third wait registered.
                            constexpr std::uint64_t remaining=897000000;
                            const bool deadline_valid=w && w->timeout==timeout &&
                                (timeout?remaining<=UINT64_MAX-clock_us_ && w->deadline==clock_us_+remaining:!w->deadline);
                            return c.state==Child::runnable && c.detached && c.tid==id && c.parent==0 &&
                                   c.creator_id==q.id(0) && !c.tls_released && deadline_valid &&
                                   !q.joins[index] && !q.flag_waits[index] && !q.mutex_waits[index] && !q.sleep_waits[index] &&
                                   validate_pair_semaphore_wait(index,main) &&
                                   mem.covers(Memory::worker_stack_at(index-1),Memory::worker_stack_bytes) &&
                                   mem.covers(Memory::worker_tls_at(index-1),1) &&
                                   !Memory::worker_address(out,index-1) && !Memory::worker_address(desc,index-1) &&
                                   !Memory::worker_address(name,index-1);
                        };
                        // Same actual poster descriptor, distinct argument2 and new
                        // opaque identity, only after the previous poster's real
                        // wrapper exit and join reaped the entire private mapping.
                        if(others_absent && reaped_slot(1,0x100000e) && q.children[0].detached &&
                           reaped_slot(10,0x1000011) && q.children[9].wave_joinable &&
                           q.children[9].exit_value==q.wave_stats.exit_value &&
                           peer_wait(7,0x100000f,0) && peer_wait(8,0x1000010,900000000) &&
                           q.semaphore_waits[7]->id==q.semaphore_waits[8]->id &&
                           q.semaphore_waits[7]->sequence<q.semaphore_waits[8]->sequence &&
                           q.last_accepted && q.last_accepted->caller==q.id(0) &&
                           q.last_accepted->flags==1 && q.last_accepted->argument==1 &&
                           q.last_accepted->descriptor==desc &&
                           q.last_accepted->priority==prio && q.last_accepted->stack_bytes==sz){
                            target=10;wave=true;
                        }
                    }else if(flags==0 && q.semaphore_detached_final && !arg &&
                             q.sequential_stats.joined==1 && q.reuse_stats.creates==3 && q.reuse_stats.reaped==3 &&
                             q.reuse_stats.last_id==0x1000010 && q.reuse_stats.last_reaped_id==0x1000010 &&
                             q.reuse_stats.last_reaped_slot==7 && q.wave_stats.creates==2 && q.wave_stats.joined==2 &&
                             q.wave_stats.id==0x1000012 && q.wave_stats.slot==9 &&
                             q.semaphore_stats.posts==2 && q.semaphore_stats.woken==3 &&
                             q.semaphore_count==1 && q.semaphores[0].value==0 &&
                             q.sleep_stats.enqueued==4 && q.sleep_stats.completed==4 &&
                             !q.sleep_stats.immediate && q.sleep_stats.last_caller==q.id(0) &&
                             q.sleep_stats.last_seconds==2 && q.sleep_stats.last_deadline==clock_us_){
                        bool others_absent=true;
                        for(std::size_t i=1;i<q.children.size();++i)
                            if(i!=6 && i!=7 && i!=9 && q.children[i].state!=Child::absent)others_absent=false;
                        bool no_pending=true;
                        for(std::size_t i=0;i<q.context_limit;++i)
                            if(q.joins[i] || q.flag_waits[i] || q.mutex_waits[i] || q.sleep_waits[i] || q.semaphore_waits[i])
                                no_pending=false;
                        const auto reaped_slot=[&](std::size_t index,std::uint64_t id){
                            const auto& c=q.children[index-1];
                            return c.state==Child::reaped && c.tid==id && c.parent==0 &&
                                   c.creator_id==q.id(0) && c.tls_released &&
                                   !mem.covers(Memory::worker_stack_at(index-1),1) && !mem.covers(Memory::worker_tls_at(index-1),1);
                        };
                        // Original final detached generation after two real poster
                        // sleep/post/join cycles and all three previous waiter
                        // wrappers have completed and reaped. There is no live
                        // peer or pending request to replace; use only slot0.
                        if(others_absent && no_pending && reaped_slot(1,0x100000e) && q.children[0].detached &&
                           reaped_slot(7,0x100000f) && q.children[6].detached &&
                           reaped_slot(8,0x1000010) && q.children[7].detached &&
                           reaped_slot(10,0x1000012) && q.children[9].wave_joinable &&
                           q.children[9].exit_value==q.wave_stats.exit_value){
                            target=1;reuse=true;
                        }
                    }else if(flags==1 && q.semaphore_poster_overflow && arg==30 &&
                             q.sequential_stats.joined==1 && q.reuse_stats.creates==4 &&
                             q.reuse_stats.reaped==3 && q.reuse_stats.last_id==0x1000013 &&
                             q.reuse_stats.last_slot==0 && q.reuse_stats.last_reaped_id==0x1000010 &&
                             q.wave_stats.creates==2 && q.wave_stats.joined==2 &&
                             q.wave_stats.id==0x1000012 && q.wave_stats.slot==9 &&
                             q.semaphore_stats.posts==2 && q.semaphore_stats.woken==3 &&
                             q.semaphore_count==1 && q.semaphores[0].value==0 &&
                             q.sleep_stats.enqueued==4 && q.sleep_stats.completed==4 &&
                             q.sleep_stats.last_deadline==clock_us_ &&
                             q.last_poster && q.last_poster->caller==q.id(0) &&
                             q.last_poster->flags==1 && q.last_poster->argument==2 &&
                             q.last_poster->descriptor==desc &&
                             q.last_poster->priority==prio && q.last_poster->stack_bytes==sz){
                        // A fresh third poster may use only the genuinely reaped
                        // poster slot, while the fourth detached waiter is intact.
                        const auto& c=q.children[0];const auto& w=q.semaphore_waits[1];
                        const auto& old_poster=q.children[9];
                        bool no_other_wait=true;
                        for(std::size_t i=0;i<q.context_limit;++i)
                            if(q.joins[i] || q.flag_waits[i] || q.mutex_waits[i] || q.sleep_waits[i] ||
                               (i!=1 && q.semaphore_waits[i]))no_other_wait=false;
                        if(no_other_wait && c.state==Child::runnable && c.detached && c.tid==0x1000013 &&
                           c.parent==0 && c.creator_id==q.id(0) && !c.tls_released && w &&
                           w->id==q.semaphores[0].id && !w->timeout && !w->deadline &&
                           validate_pair_semaphore_wait(1,main) &&
                           mem.covers(Memory::worker_stack_at(0),Memory::worker_stack_bytes) &&
                           mem.covers(Memory::worker_tls_at(0),1) &&
                           !Memory::worker_address(out,0) && !Memory::worker_address(desc,0) &&
                           !Memory::worker_address(name,0) &&
                           old_poster.state==Child::reaped && old_poster.tid==0x1000012 &&
                           old_poster.parent==0 && old_poster.creator_id==q.id(0) &&
                           old_poster.wave_joinable && old_poster.tls_released &&
                           old_poster.exit_value==q.wave_stats.exit_value &&
                           !mem.covers(Memory::worker_stack_at(9),1) &&
                           !mem.covers(Memory::worker_tls_at(9),1)){
                            target=10;wave=true;
                        }
                    }
                }else if(!current && q.detached_reuse && q.master_reaped){
                    const bool allow_detached=flags==0 && q.reuse_stats.creates<PpuThreadPair::reuse_limit;
                    const bool allow_joinable=flags==1 && q.joinable_wave &&
                        q.reuse_stats.creates==PpuThreadPair::reuse_limit && !q.wave_stats.creates;
                    if(allow_detached || allow_joinable){
                        if(q.children[0].state==Child::reaped)target=1;
                        else for(std::size_t i=7;i<std::min<std::size_t>(q.context_limit,allow_joinable?11:10);++i)
                            if(q.children[i-1].state==Child::absent || q.children[i-1].state==Child::reaped){target=i;break;}
                        reuse=allow_detached && target<q.context_limit;
                        wave=allow_joinable && target<q.context_limit;
                    }
                }else if(current==1 && q.context_limit>=3 && !q.children[0].detached && q.id(1)==PpuThreadPair::original_id(1)){
                    // The detached extension is not an extra original sibling slot.
                    for(std::size_t i=2;i<std::min<std::size_t>(q.context_limit,7);++i)
                        if(q.children[i-1].state==Child::absent){target=i;break;}
                }
                const auto wanted_priority=1500u+static_cast<unsigned>(!reuse && !wave && target>=2?target-2:0);
                if(!target || target>=q.context_limit || target>q.children.size() || !tls_ready_ || prio!=wanted_priority ||
                   sz!=Memory::worker_stack_bytes || flags!=(reuse?0u:1u) || !mem.valid_output(out,8) ||
                   !desc || (desc&7) || mem.data_prefix(desc,8,false)!=8 || !name_bytes ||
                   !mem.nul_within(name,name_bytes))return fail(Stop::model_limit);
                const auto pc=mem.read(desc,4),toc=mem.read(desc+4,4);
                if(!imports_.callback_target(pc) || (toc&3) || !q.initialized)return fail(Stop::model_limit);
                if(!mem.map_worker_thread(std::span<const std::uint8_t>{q.tls_image.data(),tls_->filesz},tls_->memsz,target-1))
                    return fail(Stop::model_limit);
                auto& child=q.children[target-1];child=PpuThreadPair::ChildSlot{};child.cpu.pc=pc;
                child.cpu.gpr[1]=Memory::worker_stack_at(target-1)+Memory::worker_stack_bytes-0x70;
                child.cpu.gpr[2]=toc;child.cpu.gpr[3]=arg;child.cpu.gpr[13]=Memory::worker_tp_at(target-1);
                child.parent=current;child.creator_id=q.id(current);child.priority=static_cast<std::uint32_t>(prio);
                child.detached=reuse;child.wave_joinable=wave;child.sequential_joinable=sequential;child.tid=reuse?(q.semaphore_detached_first?(q.semaphore_detached_final&&q.reuse_stats.creates==3?0x1000013ull:0x100000eull+q.reuse_stats.creates):0x1000008ull+q.reuse_stats.creates):wave?(q.semaphore_poster_joinable?(q.semaphore_poster_overflow&&q.wave_stats.creates==2?0x1000014ull:0x1000011ull+q.wave_stats.creates):0x100000cull):sequential?0x100000dull:PpuThreadPair::original_id(target);
                if(reuse){++q.reuse_stats.creates;q.reuse_stats.last_id=child.tid;q.reuse_stats.last_slot=target-1;}
                if(wave){q.last_poster=q.last_create;++q.wave_stats.creates;q.wave_stats.id=child.tid;q.wave_stats.slot=target-1;}
                if(sequential){++q.sequential_stats.creates;q.sequential_stats.id=child.tid;}
                child.state=Child::runnable;mem.write(out,8,q.id(target));p.gpr[3]=0;q.last_accepted=q.last_create;++q.stats.creates;
                continue;
            }
            if(q.exit_wrapper && imp->thread_exit_wrapper()){
                auto& xs=q.exit_stats;
                ++xs.attempts;xs.last_caller=q.id(current);xs.last_value=p.gpr[3];xs.last_tp=p.gpr[13];
                // No thread atexit registration imports are admitted: this
                // is the callback-free wrapper, not general PRX teardown
                // or process exit. Never return into the exited guest.
                if(!worker || !q.running(current))return fail(Stop::model_limit);
                auto& child=q.children[current-1];
                bool leaves_zombies=false;
                for(std::size_t i=1;i<q.context_limit;++i){
                    if(!q.live(i) || q.children[i-1].parent!=current || q.children[i-1].creator_id!=q.id(current))continue;
                    // In this opt-in subset only a master whose children
                    // have already exited through the TLS-release wrapper
                    // may leave their actual joinable zombie stacks/IDs.
                    if(current!=1 || !orphan_zombie(i))return fail(Stop::model_limit);
                    leaves_zombies=true;
                }
                if(child.tls_released || p.gpr[13]!=Memory::worker_tp_at(current-1) ||
                   !mem.covers(Memory::worker_tls_at(current-1),1) ||
                   !mem.covers(Memory::worker_stack_at(current-1),1) ||
                   !pair_mutex_lifecycle_safe(mem,current) || pending_private_output(current))
                    return fail(Stop::model_limit);
                const bool joining=q.joins[child.parent] && q.joins[child.parent]->target==current;
                if(joining && (child.detached || !valid_saved_join(child.parent,current)))return fail(Stop::model_limit);
                // All potentially failing guest state checks precede the
                // TLS release, exit state, and optional join publication.
                if(!mem.release_worker_tls(current-1))return fail(Stop::model_limit);
                child.tls_released=true;child.exit_value=p.gpr[3];child.state=Child::exited;
                ++q.stats.exits;++xs.completed;if(leaves_zombies)++q.zombie_stats.master_exits;
                if(child.detached){
                    if(!mem.reap_worker_stack(current-1))return fail(Stop::model_limit);
                    child.state=Child::reaped;++q.reuse_stats.reaped;q.reuse_stats.last_reaped_id=child.tid;q.reuse_stats.last_reaped_slot=current-1;
                }else if(joining && !complete_join(child.parent))return fail(Stop::model_limit);
                continue;
            }
            if(q.sync_services && (imp->kind()==PrxKind::clock || (!worker && (imp->kind()==PrxKind::on_exitspawn || imp->kind()==PrxKind::on_Exitspawn)))){
                if(const auto outcome=dispatch_import(imp->kind(),p,mem);outcome!=Stop::running)return fail(outcome);
                continue;
            }
            if(q.sync_services && (imp->kind()==PrxKind::lwmutex_create || imp->kind()==PrxKind::lwmutex_lock ||
               imp->kind()==PrxKind::lwmutex_unlock || imp->kind()==PrxKind::lwmutex_destroy)){
                if(const auto outcome=pair_lwmutex_import(imp->kind(),main,p,mem,current);outcome!=Stop::running)
                    return fail(outcome);
                continue;
            }
            // No callback, file, timer or device semantics are silently
            // inherited from the earlier single-context implementation.
            return fail(Stop::unhandled_import);
        }
        const auto n=p.gpr[11];
        if(q.context_limit>=5 && n==142){
            // Observed sys_timer_sleep(u32 seconds), not a host sleep or
            // instruction-based time estimate. Old profiles remain unchanged.
            const auto seconds=p.gpr[3];
            constexpr std::uint64_t scale=1000000;
            if(seconds>event_timeout_limit_us/scale || seconds>(UINT64_MAX-clock_us_)/scale)
                return fail(Stop::model_limit,n);
            const auto deadline=clock_us_+seconds*scale;
            q.sleep_stats.last_caller=q.id(current);q.sleep_stats.last_seconds=seconds;q.sleep_stats.last_deadline=deadline;
            if(!seconds){p.gpr[3]=0;++q.sleep_stats.immediate;continue;}
            q.sleep_waits[current]=PpuThreadPair::SleepWait{p.pc,seconds,deadline};
            ++q.sleep_stats.enqueued;continue;
        }
        if(q.sync_services && n==48){
            // Only the admitted live worker's actual requested priority is
            // known; do not invent a main priority or implement scheduling.
            if(!worker || p.gpr[3]!=q.id(current) || !q.running(current))return fail(Stop::model_limit,n);
            if(!mem.valid_output(p.gpr[4],4))return fail(Stop::memory,n);
            mem.write(p.gpr[4],4,q.children[current-1].priority);p.gpr[3]=0;continue;
        }
        if(q.sync_services && (n==348 || n==352 || n==403)){
            const auto outcome=n==403?capture_tty(p,mem):query_or_allocate_memory(n,p,mem);
            if(outcome!=Stop::running)return fail(outcome,n);
            continue;
        }
        if(q.semaphore_enabled && (n==90 || n==91 || n==92 || n==93 || n==94 || n==114)){
            const auto outcome=pair_semaphore_syscall(n,main,p,mem,current);
            if(outcome!=Stop::running)return fail(outcome,n);
            continue;
        }
        if(q.event_queues && (n==82 || n==83 || n==85 || n==86 || n==87 || n==118 || n==132 || n==139)){
            const auto outcome=pair_flag_syscall(n,main,p,mem,current);
            if(outcome!=Stop::running)return fail(outcome,n);
            continue;
        }
        if(worker && n==41){
            auto& child=q.children[current-1];
            // The new detached subset requires the actual user wrapper so
            // that its TLS is released before stack teardown; raw is not
            // silently treated as that wrapper.
            if(child.detached || child.sequential_joinable || (q.semaphore_poster_joinable && child.wave_joinable))return fail(Stop::model_limit,n);
            // A parent cannot exit while any admitted descendant is live or
            // an exited child has not been joined.
            for(std::size_t i=1;i<q.context_limit;++i)
                if(q.live(i) && q.children[i-1].parent==current)return fail(Stop::model_limit,n);
            if(q.sync_services && !pair_mutex_lifecycle_safe(mem,current))return fail(Stop::model_limit,n);
            child.exit_value=p.gpr[3];child.state=Child::exited;++q.stats.exits;
            // An exited sibling is not the target of an outstanding join
            // on its brother. Keep it mapped/exited until the real parent
            // later names its ID in a separate join.
            if(q.joins[child.parent] && q.joins[child.parent]->target==current &&
               !complete_join(child.parent))return fail(Stop::model_limit,n);
            continue;
        }
        if(n==44 && (!worker || q.context_limit>=3)){
            std::size_t target=q.context_limit;
            for(std::size_t i=1;i<q.context_limit;++i)
                if(p.gpr[3]==q.id(i) && q.live(i) && join_authorized(i,current)){target=i;break;}
            if(target>=q.context_limit || !valid_join_out(p.gpr[4],target,current))return fail(Stop::model_limit,n);
            q.joins[current]=PpuThreadPair::JoinWait{target,p.gpr[4],p.pc};
            if(q.children[target-1].state==Child::runnable)++q.stats.blocked_joins;
            else if(!complete_join(current))return fail(Stop::model_limit,n);
            continue;
        }
        if(!worker && n==3){
            if(q.semaphore_enabled && semaphore_waiters())return fail(Stop::model_limit,n);
            if(q.children[0].state!=Child::reaped)return fail(Stop::model_limit,n);
            for(std::size_t i=2;i<q.context_limit;++i)
                if(q.live(i) && (!orphan_zombie(i) || pending_private_output(i)))return fail(Stop::model_limit,n);
            if(q.sync_services){
                if(!pair_mutex_lifecycle_safe(mem,0))return fail(Stop::model_limit,n);
                // Actual guest process termination releases remaining
                // zombie stack mappings. This is not a join or fake exit.
                if(q.zombie_master_exit)for(std::size_t i=2;i<q.context_limit;++i)if(q.live(i)){
                    if(!mem.reap_worker_stack(i-1))return fail(Stop::model_limit,n);
                    q.children[i-1].state=Child::reaped;++q.zombie_stats.process_reaps;
                }
                q.mutex_stats.reaped+=mutex_count_;mutex_count_=0;mutexes_.fill({});
            }
            if(q.event_queues)close_event_flags();
            if(q.semaphore_enabled){
                q.semaphore_stats.reaped+=q.semaphore_count;q.semaphore_count=0;q.semaphores.fill({});
            }
            mem.close_user_pages();
            trap.reason=Stop::guest_exit;
            return *(terminal_=Lv2Result{trap,n,std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(p.gpr[3]))});
        }
        return fail(Stop::unhandled_syscall,n);
    }
    return {{Stop::budget,retired,main.pc,0}};
}
Lv2Result Lv2Process::run(Ppu& ppu, Memory& memory, std::uint64_t budget) {
    if(thread_pair_)return run_thread_pair(ppu,memory,budget);
    if(budget && owned_main_stack_page_query_enabled_ && main_cpu_ && (main_cpu_!=&ppu || main_memory_!=&memory))
        return {{Stop::model_limit,0,ppu.pc,0}};
    if(budget && main_priority_ && (main_priority_->cpu!=&ppu || main_priority_->memory!=&memory))
        return {{Stop::model_limit,0,ppu.pc,0}};
    // Pin the logical main thread before its first guest instruction (regardless of
    // which import it calls first). Merely polling with a zero budget cannot claim it.
    if (budget && !main_cpu_) {
        main_cpu_=&ppu; main_memory_=&memory;
        if(gcm_flip_handler_)gcm_flip_handler_->initial_toc=ppu.gpr[2];
    }
    if(budget && (ram_output_ || tty_large_capture_ || event_flags_enabled_ || rsx_resources_ || sparse_spinlock_init_ || spu_resource_limits_reference_enabled_ || lwcond_reference_enabled_) && (main_cpu_!=&ppu || main_memory_!=&memory))
        return {{Stop::model_limit,0,ppu.pc,0}}; // cannot terminate or change another address space
    if (terminal_) {
        auto result = *terminal_;
        result.cpu.retired = 0;
        return result;
    }

    if (blocked_) {
        // A zero-instruction poll may still complete a wait. Never let a
        // different CPU or address space consume the pending event result.
        if((pending_flag_wait_ || pending_lwcond_wait_ || experimental_flip_sleep_pc_ || (rsx_xrgb_poll_sleep_ && rsx_xrgb_poll_sleep_->pending_pc)) && (main_cpu_!=&ppu || main_memory_!=&memory))
            return {{Stop::model_limit,0,ppu.pc,0}};
        if (clock_us_ < wake_us_) {
            auto result = *blocked_;
            result.cpu.retired = 0;
            return result;
        }
        // The sc was already retired when the wait was registered.
        if(pending_flag_wait_){
            const auto pending=*pending_flag_wait_;
            const auto flags=event_flags();
            const auto flag=std::find_if(flags.begin(),flags.end(),[&](const auto& f){return f.id==pending.id;});
            if(ppu.pc!=pending.pc || flag==flags.end() || flag->pattern!=pending.pattern ||
                (pending.out && !memory.valid_output(pending.out,8))){
                auto result=*blocked_;result.cpu.reason=Stop::model_limit;result.cpu.retired=0;
                terminal_=result;pending_flag_wait_.reset();blocked_.reset();return result;
            }
            if(pending.out)memory.write(pending.out,8,flag->pattern);
            ppu.gpr[3]=signed_result(0x8001000b); // CELL_ETIMEDOUT
            ++event_flag_stats_.timeouts;pending_flag_wait_.reset();
        }else if(pending_lwcond_wait_){
            if(!complete_lwcond_wait(ppu,memory)){
                auto result=*blocked_;result.cpu.reason=Stop::model_limit;result.cpu.retired=0;
                terminal_=result;pending_lwcond_wait_.reset();blocked_.reset();return result;
            }
        }else if(rsx_xrgb_poll_sleep_ && rsx_xrgb_poll_sleep_->pending_pc){
            auto& w=*rsx_xrgb_poll_sleep_;
            const bool delivered=rsx_xrgb_completion_model_ && rsx_xrgb_completion_model_->completed;
            if(rsx_xrgb_completion_model_ && rsx_xrgb_completion_model_->pending){
                auto result=*blocked_;result.cpu.retired=0;return result;
            }
            bool valid=ppu.pc==*w.pending_pc && ppu.gpr[3]==200u && ppu.gpr[11]==141u && w.requested==1 && !w.completed &&
                w.deadline==clock_us_ && valid_xrgb_poll_sleep(memory,delivered);
            for(unsigned i=0;i<4;++i)valid=valid && memory.read(reports+0x10+4*i,4)==(delivered?0u:w.reserved_slot[i]);
            if(!valid){
                auto result=*blocked_;result.cpu.reason=Stop::model_limit;result.cpu.retired=0;
                terminal_=result;w.pending_pc.reset();blocked_.reset();return result;
            }
            // Only the PPU sleep returns. No flip or reserved label signal.
            ppu.gpr[3]=0;++w.completed;w.pending_pc.reset();
        }else if(experimental_flip_sleep_pc_){
            // Exactly the observed guest flip-poll usleep, with explicit
            // virtual wake on this process only. Neither waking nor time
            // advancement signals a flip; actual latch has already done so.
            if(ppu.pc!=*experimental_flip_sleep_pc_ || ppu.gpr[3]!=300u || !experimental_prefix_flip_ ||
               !experimental_prefix_flip_->front || experimental_prefix_flip_->virtual_sleep_requests!=1 ||
               experimental_prefix_flip_->virtual_sleep_completions || !flip_waiting_ || !flip_waiting_->done ||
               !rsx_draw_prefix_ || experimental_prefix_flip_->front->quality!=*rsx_draw_prefix_ ||
               !memory.covers(control,Memory::rsx_context_bytes) || !memory.rsx_local_size()){
                auto result=*blocked_;result.cpu.reason=Stop::model_limit;result.cpu.retired=0;
                terminal_=result;experimental_flip_sleep_pc_.reset();blocked_.reset();return result;
            }
            ppu.gpr[3]=0;++experimental_prefix_flip_->virtual_sleep_completions;
            experimental_flip_sleep_pc_.reset();
        }else ppu.gpr[3] = 0;
        blocked_.reset();
    }
    std::uint64_t retired = 0;
    while (retired < budget) {
        if(!service_spu_group_execution()){
            // Preserve the actual separate SPU Result, not a PPU exit/fault PC.
            terminal_=Lv2Result{{Stop::model_limit,retired,ppu.pc,0}};return *terminal_;
        }
        if(!service_rsx_context(memory)) {
            terminal_=Lv2Result{{Stop::model_limit,retired,ppu.pc,0}};
            return *terminal_;
        }
        // The idle profile has no FIFO engine; catch publication/forged
        // device-owned words immediately after a guest store, before polling.
        auto trap=(rsx_context_ || (spu_group_reference_&&spu_group_reference_->started))?ppu.step(memory):ppu.run(memory,budget-retired);
        retired += trap.retired;
        trap.retired = retired;
        if(!service_rsx_context(memory)) {
            trap.reason=Stop::model_limit;terminal_=Lv2Result{trap};return *terminal_;
        }
        if(trap.reason==Stop::running) continue;
        if (trap.reason != Stop::syscall) return {trap};

        if(gcm_first_segment_ && trap.pc==gcm_first_segment_->callback+8) {
            gcm_callback_blocked_=true;trap.reason=Stop::model_limit;
            terminal_=Lv2Result{trap};return *terminal_;
        }
        if (const auto* imp=imports_.at_trap(trap.pc)) {
            ++import_calls_;
            if (tls_ && imp->initialize_tls()) {
                const auto outcome=initialize_main_tls(ppu,memory);
                if(outcome!=Stop::running){
                    trap.reason=outcome;
                    if(outcome==Stop::model_limit)trap.detail=imp->nid;
                    terminal_=Lv2Result{trap};return *terminal_;
                }
                continue; // void import, no invented status in r3
            }
            if (imp->library=="cellGcmSys" && imp->nid==0x15bae46b)
                gcm_probe_=inspect_gcm_init(ppu,memory);
            const auto outcome=lwcond_reference_enabled_ && imp->lwcond_reference()
                ?lwcond_reference_import(imp->nid,ppu,memory)
                :spu_image_reference_enabled_ && imp->library=="sysPrxForUser" && imp->nid==0xebe5f72f
                ?import_spu_image(ppu,memory)
                :spu_image_reference_enabled_ && imp->library=="sysPrxForUser" && imp->nid==0xe0da8efd
                ?close_spu_image(ppu,memory)
                :spurs_prefix_reference_enabled_ && imp->library=="cellSpurs" && imp->nid==0x07529113
                ?set_spurs_attribute_prefix(ppu,memory)
                :spurs_attribute_reference_enabled_ && imp->library=="cellSpurs" && imp->nid==0x95180230
                ?initialize_spurs_attribute(ppu,memory)
                :mmapper_teardown_reference_enabled_ && imp->library=="sysPrxForUser" && imp->nid==0x4643ba6e
                ?mmapper_unmap_memory(ppu,memory)
                :mmapper_teardown_reference_enabled_ && imp->library=="sysPrxForUser" && imp->nid==0x409ad939
                ?mmapper_free_memory(ppu,memory)
                :mmapper_memory_object_enabled_ && imp->mmapper_allocate_memory()
                ?mmapper_allocate_memory(ppu,memory)
                :disconnected_pad_info_enabled_ && imp->pad_info()
                ?disconnected_pad_info(ppu,memory)
                :disconnected_pad_io_enabled_ && imp->pad_init()
                ?disconnected_pad_init(ppu,memory)
                :sparse_spinlock_unlock_enabled_ && imp->sparse_spinlock_unlock()
                ?sparse_spinlock_unlock(ppu,memory)
                :sparse_spinlock_lock_enabled_ && imp->sparse_spinlock_lock()
                ?sparse_spinlock_lock(ppu,memory)
                :sparse_spinlock_init_ && imp->sparse_spinlock_initialize()
                ?sparse_spinlock_initialize(ppu,memory)
                :gcm_flip_handler_ && imp->gcm_flip_handler()
                ?gcm_flip_handler_import(ppu,memory)
                :gcm_bind_tile_enabled_ && imp->gcm_bind_tile()
                ?gcm_bind_tile_import(ppu,memory)
                :gcm_tile_info_ && imp->gcm_tile_info()
                ?gcm_tile_info_import(ppu,memory)
                :gcm_tiled_pitch_enabled_ && imp->gcm_tiled_pitch()
                ?gcm_tiled_pitch_import(ppu,memory)
                :gcm_debug_output_ && imp->gcm_debug_output()
                ?gcm_debug_output_import(ppu,memory)
                :rsx_xrgb_logical_timestamp_reads_ && imp->gcm_timestamp()
                ?gcm_xrgb_logical_timestamp_import(ppu,memory)
                :gcm_indexed_wait_flip_enqueue_enabled_ && imp->gcm_wait_flip()
                ?gcm_indexed_wait_flip_enqueue_import(ppu,memory)
                :gcm_xrgb_wait_flip_enqueue_enabled_ && imp->gcm_wait_flip()
                ?gcm_xrgb_wait_flip_enqueue_import(ppu,memory)
                :gcm_sdk_flip_enqueue_enabled_ && imp->gcm_sdk_flip()
                ?gcm_sdk_flip_enqueue_import(ppu,memory)
                :flip_append_ && imp->flip_append()
                ?flip_append_import(ppu,memory)
                :flip_waiting_ && imp->flip_waiting()
                ?flip_waiting_import(imp->nid,ppu,memory)
                :sysutil_pending_ && imp->sysutil_poll()
                ?sysutil_poll_import(ppu,memory)
                :sysutil_registry_ && imp->sysutil_registry()
                ?sysutil_registry_import(imp->nid,ppu,memory)
                :display_setup_ && imp->display_setup()
                ?display_setup_import(imp->nid,ppu,memory)
                :virtual_video_ && (imp->virtual_video() ||
                    (virtual_video_availability_enabled_ && imp->library=="cellSysutil" && imp->nid==0xa322db75))
                ?virtual_video_import(imp->nid,ppu,memory)
                :gcm_graphics_handler_ && imp->gcm_graphics_handler()
                ?gcm_graphics_handler_import(ppu,memory)
                :gcm_label_address_enabled_ && imp->gcm_label_address()
                ?gcm_label_address_import(ppu,memory)
                :gcm_first_segment_enabled_ && imp->gcm_first_segment()
                    ?gcm_first_segment_import(imp->nid,ppu,memory)
                    :dispatch_import(imp->kind(),ppu,memory);
            if(outcome==Stop::timer_wait && pending_lwcond_wait_){
                trap.reason=outcome;trap.detail=imp->nid;blocked_=Lv2Result{trap};return *blocked_;
            }
            if (outcome!=Stop::running) {
                trap.reason=outcome;
                trap.detail=imp->nid;
                terminal_=Lv2Result{trap};
                if (outcome==Stop::guest_exit) // documented signed 32-bit API argument
                    terminal_->exit_status=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(ppu.gpr[3]));
                return *terminal_;
            }
            continue; // PC already points at the guest blr; preserve guest LR/TOC and budget.
        }
        constexpr std::uint64_t getpid = 1;
        constexpr std::uint64_t process_exit = 3;
        const auto number = ppu.gpr[11];
        switch (number) {
        case 48: { // sys_ppu_thread_get_priority
            if(!main_priority_query_enabled_){
                trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            const auto id=ppu.gpr[3],out=ppu.gpr[4];
            if(!main_priority_ || main_priority_->cpu!=&ppu || main_priority_->memory!=&memory ||
               !tls_ready_ || ppu.gpr[13]!=CellTls::tp || !memory.sparse_initial_tls_active() || id>UINT32_MAX){
                trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            // Single-main profile has no other live PPU thread IDs.
            if(id!=main_thread_id){ppu.gpr[3]=signed_result(0x80010005u);break;}
            if((out&3) || out<memory.main_stack_begin() || out>Memory::stack_end-4 ||
               !memory.valid_output(out,4) || memory.data_prefix(out,4,true)!=4){
                trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            memory.write(out,4,main_priority_->value);ppu.gpr[3]=0;break;
        }
        case 169: { // sys_spu_initialize
            if(!spu_resource_limits_reference_enabled_){
                trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            // SDK documents 1..6 requested SPUs, up to 5 raw; preserve
            // request and reference configured six-total capacity separately.
            // Raw is a reservation count, not a created SPU. This empty-
            // process model admits no groups, scheduling or reconfiguration.
            const auto requested=ppu.gpr[3],raw=ppu.gpr[4];
            if(main_cpu_!=&ppu || main_memory_!=&memory || thread_pair_ || !tls_ready_ ||
               spu_resource_limits_ || !requested || requested>6 || raw>5 || raw>requested){
                trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            spu_resource_limits_=Lv2SpuResourceLimits{static_cast<std::uint32_t>(requested),static_cast<std::uint32_t>(raw),static_cast<std::uint32_t>(6-raw)};
            ppu.gpr[3]=0;break;
        }
        case 170: // sys_spu_thread_group_create
        case 171: { // sys_spu_thread_group_destroy
            if(!spu_group_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=number==170?create_spu_group(ppu,memory):destroy_spu_group(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 172: { // sys_spu_thread_initialize
            if(!spu_thread_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=initialize_spu_thread(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 178: { // sys_spu_thread_group_join, genuine completed group only
            if(!spu_group_join_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=join_completed_spu_group(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 184: { // sys_spu_thread_write_snr
            if(!spu_signal_wait_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=write_spu_thread_signal(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 185: // sys_spu_thread_group_connect_event (exception only)
        case 186: { // sys_spu_thread_group_disconnect_event
            if(!spu_group_exception_queue_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=connect_spu_group_exception_queue(number,ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 187: // sys_spu_thread_set_spu_cfg
        case 188: { // sys_spu_thread_get_spu_cfg
            if(!spu_signal_config_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=configure_spu_thread_signal(number,ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 191: // sys_spu_thread_connect_event
        case 192: { // sys_spu_thread_disconnect_event
            if(!spu_user_event_connection_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=connect_spu_user_event(number,ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 251: // sys_spu_thread_group_connect_event_all_threads
        case 252: { // sys_spu_thread_group_disconnect_event_all_threads
            if(!spu_common_event_port_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=connect_spu_common_event_port(number,ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 173: { // sys_spu_thread_group_start
            if(!spu_group_start_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=start_spu_group(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case getpid:
            // Ppu::run reports the sc address and has already advanced PC.
            ppu.gpr[3] = guest_pid;
            break;
        // PSL1GHT's public wrappers pass u32 microseconds (141), u32 seconds
        // (142), or pointers to two 64-bit time fields (145).
        case 141:
        case 142: {
            const auto arg = ppu.gpr[3];
            const std::uint64_t scale = number == 142 ? 1'000'000 : 1;
            if (arg > std::numeric_limits<std::uint32_t>::max() ||
                arg > (std::numeric_limits<std::uint64_t>::max() - clock_us_) / scale) {
                trap.reason = Stop::model_limit;
                terminal_ = Lv2Result{trap, number};
                return *terminal_;
            }
            if (!arg) { ppu.gpr[3] = 0; break; }
            if(rsx_context_ && rsx_xrgb_poll_sleep_){
                auto& w=*rsx_xrgb_poll_sleep_;
                if(number!=141 || arg!=200 || w.requested || w.completed || w.pending_pc ||
                   !valid_xrgb_poll_sleep(memory)){
                    trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
                }
                w.pending_pc=ppu.pc;w.deadline=clock_us_+arg;++w.requested;
                for(unsigned i=0;i<4;++i)w.reserved_slot[i]=static_cast<std::uint32_t>(memory.read(reports+0x10+4*i,4));
            }else if(rsx_context_){
                // Preserve the historical RSX timer guard except for the
                // explicitly enabled one-shot experimental headless profile
                // and exact observed polling syscall after a real latch.
                // PSL1GHT sysUsleep(300) is syscall141, argument in us.
                if(number!=141 || arg!=300 || !experimental_prefix_flip_ || !experimental_prefix_flip_->front ||
                   experimental_prefix_flip_->completed!=1 || experimental_prefix_flip_->virtual_sleep_requests ||
                   !flip_waiting_ || !flip_waiting_->done || flip_waiting_->waiting_queries!=1 || flip_waiting_->completed_queries ||
                   !rsx_draw_prefix_ || experimental_prefix_flip_->front->quality!=*rsx_draw_prefix_ || experimental_flip_sleep_pc_){
                    trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
                }
                experimental_flip_sleep_pc_=ppu.pc;++experimental_prefix_flip_->virtual_sleep_requests;
            }
            wake_us_ = clock_us_ + arg * scale;
            trap.reason = Stop::timer_wait;
            blocked_ = Lv2Result{trap, number};
            return *blocked_;
        }
        case 145: {
            const auto seconds = ppu.gpr[3], nanoseconds = ppu.gpr[4];
            // Only independent, valid, aligned pointers are in the supported ABI
            // profile. Validate both before changing a byte of guest memory.
            if (!seconds || !nanoseconds || ((seconds | nanoseconds) & 7) ||
                seconds == nanoseconds || !memory.covers(seconds, 8) ||
                !memory.covers(nanoseconds, 8)) {
                trap.reason = Stop::memory;
                terminal_ = Lv2Result{trap, number};
                return *terminal_;
            }
            memory.write(seconds, 8, clock_us_ / 1'000'000);
            memory.write(nanoseconds, 8, (clock_us_ % 1'000'000) * 1000);
            ppu.gpr[3] = 0;
            break;
        }
        case 82: case 83: case 85: case 86: case 87: case 118: case 132: case 139: {
            const auto outcome=(event_flags_enabled_ && ((number!=85 && number!=86) || event_flag_immediate_) && (number!=132 || event_flag_cancel_))?event_flag_syscall(number,ppu,memory):Stop::unhandled_syscall;
            if(outcome==Stop::timer_wait){trap.reason=outcome;blocked_=Lv2Result{trap,number};return *blocked_;}
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 90: case 91: case 93: case 94: case 114: { // independent sparse owned semaphores, optional immediate count operations
            const auto outcome=(sparse_owned_semaphore_enabled_ && ((number!=93 && number!=94) || sparse_owned_semaphore_count_ops_enabled_))?sparse_owned_semaphore_syscall(number,ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 403: { // bounded capture, shared by the explicit sync profile
            if(const auto outcome=capture_tty(ppu,memory);outcome!=Stop::running){
                trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case 330: {
            const auto outcome=mmapper_address_reservation_enabled_
                ?mmapper_reserve_address(ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 331: {
            const auto outcome=mmapper_teardown_reference_enabled_?mmapper_free_address(ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 337: {
            const auto outcome=mmapper_search_map_enabled_
                ?mmapper_search_map(ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 351: { // sys_memory_get_page_attribute: owned main-stack reference only
            if(!owned_main_stack_page_query_enabled_){
                trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            const auto addr=ppu.gpr[3],out=ppu.gpr[4],begin=std::uint64_t(memory.main_stack_begin());
            // No host addresses, other mappings, unmapped guards, worker
            // metadata or physical rights. Validate the entire 24-byte
            // guest output before writing any field.
            if(main_cpu_!=&ppu || main_memory_!=&memory || addr<begin || addr>=Memory::stack_end ||
               ppu.gpr[1]<begin || ppu.gpr[1]>=Memory::stack_end || memory.data_prefix(addr,1,false)!=1 ||
               (out&7) || out<begin || out>Memory::stack_end-24 || memory.data_prefix(out,24,true)!=24 ||
               !memory.valid_output(out,8) || !memory.valid_output(out+8,8) || !memory.valid_output(out+16,8)){
                trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            memory.write(out,8,0x40000); // read-write in this owned reference
            memory.write(out+8,8,8);     // PPU-thread access only in this profile
            memory.write(out+16,4,0x1000);
            memory.write(out+20,4,0);
            ppu.gpr[3]=0;break;
        }
        case 348: case 352: { // process-private allocation and quota query
            if(const auto outcome=query_or_allocate_memory(number,ppu,memory);outcome!=Stop::running){
                trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case 349: // sysMemoryFree(start_addr): only an exact live start can be released.
            if(rsx_mapped_fifo_ && memory.rsx_io_pins_allocation(ppu.gpr[3])){
                trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            ppu.gpr[3] = signed_result(memory.free_pages(ppu.gpr[3]) ? 0 : invalid);
            break;
        case 672: case 673: case 674: {
            const auto outcome=rsx_mapped_fifo_ && !gcm_first_segment_enabled_?rsx_mapping_syscall(number,ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){
                trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case 128: // sys_event_queue_create
        case 129: { // sys_event_queue_destroy
            if(!owned_event_queue_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=number==128?create_owned_event_queue(ppu,memory):destroy_owned_event_queue(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 130: { // sys_event_queue_receive, immediate owned FIFO only
            if(!owned_event_receive_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=receive_owned_event(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 133: { // quiescent owned PPU queue drain, separately opted in
            if(!owned_event_queue_quiescent_cleanup_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=drain_owned_event_queue(ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 134: case 135: case 136: case 137: case 138: {
            if(!owned_local_event_port_reference_enabled_){trap.reason=Stop::unhandled_syscall;terminal_=Lv2Result{trap,number};return *terminal_;}
            const auto outcome=owned_local_event_port_syscall(number,ppu,memory);
            if(outcome!=Stop::running){trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;}
            break;
        }
        case 131: case 670: case 671: {
            // The owned namespace is disjoint from idle RSX queue IDs, including stale owned IDs.
            const bool owned_try=number==131 && owned_event_tryreceive_reference_enabled_ &&
                (!rsx_idle_context_ || (ppu.gpr[3]>=0x8d010000u&&ppu.gpr[3]<=0x8d0100ffu));
            const auto outcome=owned_try?tryreceive_owned_events(ppu,memory):
                (rsx_idle_context_ && !gcm_first_segment_enabled_ && !(number==131 && has_owned_event_queue_id(ppu.gpr[3]))?rsx_context_syscall(number,ppu,memory):Stop::unhandled_syscall);
            if(outcome!=Stop::running){
                trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case 668: case 669: case 675: {
            const auto outcome=rsx_resources_ && !gcm_first_segment_enabled_?rsx_resource_syscall(number,ppu,memory):Stop::unhandled_syscall;
            if(outcome!=Stop::running){
                trap.reason=outcome;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case 801: case 803: case 804: case 809: case 818: case 834: {
            auto stop=Stop::unhandled_syscall;
            if(ram_output_){
                const bool admitted=main_cpu_==&ppu && main_memory_==&memory &&
                    (!rsxtimestamp_ram_output_enabled_ || (!thread_pair_ && tls_ready_ &&
                      mmapper_memory_object_ && memory.mmapper_mapped()));
                // Descriptor 0..2 are not private log descriptors. Once this
                // startup profile reaches a standard-stream stat, refuse it
                // before the private file handler could invent CELL_EBADF for
                // an unmodeled standard stream. No terminal metadata yet.
                const bool standard_stat=tls_second_lwmutex_lock_enabled_ && number==809 && ppu.gpr[3]<3;
                const auto stat_out=ppu.gpr[4];
                const bool owned_stat_out=stdout_fstat_owned_stack_enabled_ && !thread_pair_ && tls_ready_ &&
                    ppu.gpr[13]==Memory::initial_tls_tp && memory.sparse_initial_tls_active() && !(stat_out&3);
                if(admitted && standard_stat && stdout_fstat_error_enabled_ && ppu.gpr[3]==1 &&
                    (stat_out==0xd01000e0 || owned_stat_out) && stat_out>=memory.main_stack_begin() &&
                    stat_out<=Memory::stack_end-52 && memory.data_prefix(stat_out,52,true)==52){
                    // The pinned libc writes stdout via a TTY channel, distinct
                    // from regular FS descriptor IDs (start at 3 in the reference
                    // implementation). Raw filesystem fstat on 1 therefore fails
                    // lookup before touching the supplied stat object. No invented
                    // successful TTY fstat or native filesystem operation.
                    ppu.gpr[3]=signed_result(0x8001002au);++stdout_fstat_errors_;stop=Stop::running;
                }else {
                    // The newly admitted mapped TTY read does not grant mapped
                    // reads to another sink. A real mapped file write remains
                    // an explicit model boundary, not a fictional bad pointer.
                    const bool mapped_file_write=mapped_tty_capture_enabled_ && number==803 && memory.mmapper_mapped() &&
                        ppu.gpr[5] && ppu.gpr[4]>=Memory::mmapper_map_base &&
                        ppu.gpr[4]-Memory::mmapper_map_base<memory.mmapper_backing_size();
                    const bool mapped_append=mapped_file_write && mapped_ramfs_append_enabled_ && admitted &&
                        !thread_pair_ && tls_ready_ && ppu.gpr[13]==Memory::initial_tls_tp && mmapper_memory_object_ &&
                        ppu.gpr[3]==3 && ram_output_->live() &&
                        ppu.gpr[5]<=memory.mmapper_backing_size()-(ppu.gpr[4]-Memory::mmapper_map_base) && memory.covers(ppu.gpr[4],ppu.gpr[5]) &&
                        ppu.gpr[6]>=memory.main_stack_begin() && ppu.gpr[6]<=Memory::stack_end-8 &&
                        memory.valid_output(ppu.gpr[6],8) && memory.data_prefix(ppu.gpr[6],8,true)==8;
                    stop=admitted && !standard_stat && (!mapped_file_write || mapped_append) ?
                        ram_output_->syscall(number,ppu,memory,clock_us_,mapped_append) : Stop::model_limit;
                }
            }
            if(stop!=Stop::running){
                trap.reason=stop;terminal_=Lv2Result{trap,number};return *terminal_;
            }
            break;
        }
        case process_exit:
            lwconds_.fill({});lwcond_count_=0;
            // Drop this explicitly mapped control record before its backing
            // disappears; legacy queue retirement policy is unchanged.
            if(mapped_lwmutex_create_enabled_ && memory.mmapper_mapped()){
                for(std::size_t i=0;i<mutex_count_;++i)
                    if(mutexes_[i].control==Memory::mmapper_map_base+0xe0){
                        mutexes_[i]=mutexes_[--mutex_count_];mutexes_[mutex_count_]={};break;
                    }
            }
            if(tls_lwmutex_create_enabled_ && memory.sparse_initial_tls_active()){
                for(std::size_t i=0;i<mutex_count_;){
                    const auto control=mutexes_[i].control;
                    if(control==Memory::initial_tls_data+0x5d8 ||
                        (tls_second_lwmutex_create_enabled_ && control==Memory::initial_tls_data+0x698) ||
                        (tls_third_lwmutex_create_enabled_ && control==Memory::initial_tls_data+0x758)){
                        mutexes_[i]=mutexes_[--mutex_count_];mutexes_[mutex_count_]={};
                    }else ++i;
                }
            }
            if(mmapper_memory_object_){memory.close_mmapper_object();mmapper_memory_object_.reset();second_mmapper_object_.reset();}
            if(extended_mmapper_allocation_enabled_)memory.close_user_pages();
            memory.close_spu_image_backing();spu_image_reference_.reset();
            memory.close_spu_group_context();close_spu_thread_references();spu_group_reference_.reset();close_owned_event_queues();
            close_sparse_owned_semaphores();
            mmapper_address_reservation_.reset();
            sparse_spinlocks_.fill({});sparse_spinlock_count_=0;
            if(ram_output_)ram_output_->process_terminated();
            disconnected_pad_io_.reset();
            if(gcm_graphics_handler_)gcm_graphics_handler_->handler.reset();
            if(event_flags_enabled_)close_event_flags();
            if(rsx_resources_){memory.close_rsx_resources();rsx_handle_=0;rsx_context_.reset();}
            trap.reason = Stop::guest_exit;
            terminal_ = Lv2Result{trap, number, std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(ppu.gpr[3]))};
            return *terminal_;
        default:
            trap.reason = Stop::unhandled_syscall;
            terminal_ = Lv2Result{trap, number};
            return *terminal_;
        }
        if(!service_rsx_context(memory)) {
            trap.reason=Stop::model_limit;terminal_=Lv2Result{trap,number};return *terminal_;
        }
    }
    return {{Stop::budget, retired, ppu.pc, 0}};
}
} // namespace cellseed

