#include "cellseed/cpu.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <new>

namespace cellseed {
bool Memory::covers_region(const std::vector<std::uint8_t>& region,std::uint64_t base,std::uint64_t a,std::uint64_t n) noexcept {
    if(region.empty() || a<base) return false;
    const auto offset=a-base;
    return offset<=region.size() && n<=region.size()-offset;
}
const SparseImageRegion* Memory::sparse_region(std::uint64_t a,std::uint64_t n) const noexcept {
    for(const auto& region:sparse_image_)
        if(covers_region(region.bytes,region.begin,a,n))return &region;
    return nullptr;
}
bool Memory::install_sparse_image(std::vector<SparseImageRegion>&& regions) noexcept {
    if(!sparse_image_.empty() || regions.empty() || regions.size()>sparse_image_region_limit ||
       bytes_.size()>sparse_image_begin || !heap_.empty() || !main_stack_.empty() ||
       !rsx_device_.empty() || !rsx_local_.empty() || !rsx_context_.empty())return false;
    std::uint64_t edge=sparse_image_begin,total=0;
    for(const auto& r:regions){
        if(r.begin<edge || r.begin%0x10000u || r.begin>=sparse_image_end ||
           r.bytes.empty() || r.bytes.size()>sparse_image_end-r.begin ||
           r.bytes.size()>sparse_image_bytes_limit-total)return false;
        edge=std::uint64_t(r.begin)+r.bytes.size();total+=r.bytes.size();
    }
    sparse_image_.swap(regions);return true;
}
bool Memory::prepare_sparse_initial_tls(std::uint32_t va,std::uint32_t filesz,std::uint32_t memsz) noexcept {
    // All bounds and provenance are validated before the exact commit.
    // The existing compact loader reserved this flat slot from PT_LOAD.
    if(!sparse_tls_template_ || sparse_initial_tls_active_ || !has_sparse_image() ||
       bytes_.size()<initial_tls_end || main_stack_.empty())return false;
    const auto& t=*sparse_tls_template_;
    if(t.va!=va || t.filesz!=filesz || t.memsz!=memsz || !memsz || filesz>memsz ||
       memsz>initial_tls_end-initial_tls_data || !t.alignment ||
       (t.alignment&(t.alignment-1)) || t.alignment>0x1000u ||
       va%t.alignment || initial_tls_data%t.alignment ||
       va>=initial_tls_region || std::uint64_t(va)+memsz>initial_tls_region ||
       va>bytes_.size() || filesz>bytes_.size()-va ||
       (filesz && data_prefix(va,filesz,false)!=filesz))return false;
    // No readable/writable ELF segment (including a caller's later
    // changed segment descriptors) may alias this reserved slot.
    const auto overlaps=[](const GuestRange& r){
        return r.length && r.begin<initial_tls_end &&
            (r.begin>=initial_tls_region || r.length>initial_tls_region-r.begin);
    };
    if(std::any_of(image_readable_.begin(),image_readable_.end(),overlaps) ||
       std::any_of(image_writable_.begin(),image_writable_.end(),overlaps))return false;
    auto* out=bytes_.data()+initial_tls_data;
    std::fill_n(out-initial_tls_system,initial_tls_system,0);
    if(filesz)std::copy_n(bytes_.data()+va,filesz,out);
    std::fill_n(out+filesz,memsz-filesz,0);
    sparse_initial_tls_active_=true;
    return true;
}
void Memory::clear_rsx_io() noexcept {
    rsx_ea_.fill(0);rsx_io_.fill(io_unmapped);second_rsx_io_.fill(io_unmapped);
}
bool Memory::covers_1m_heap(std::uint64_t ea,std::uint64_t size) const noexcept {
    if(!size || ea<arena_base || ea-arena_base>=page*heap_pages_ ||
       (ea|size)&(io_page-1) || size>page*heap_pages_-(ea-arena_base) ||
       !covers_heap(ea,size)) return false;
    const auto first=static_cast<std::size_t>((ea-arena_base)/page),count=static_cast<std::size_t>(size/page);
    return std::all_of(ownership_1m_.begin()+static_cast<std::ptrdiff_t>(first),
                       ownership_1m_.begin()+static_cast<std::ptrdiff_t>(first+count),[](bool x){return x;});
}
const std::uint16_t* Memory::rsx_reverse_slot(std::uint64_t ea) const noexcept {
    if(ea&(io_page-1))return nullptr;
    if(covers_1m_heap(ea,io_page)){
        const auto i=(ea-arena_base)/io_page;
        return i<rsx_io_.size()?&rsx_io_[static_cast<std::size_t>(i)]:nullptr;
    }
    if(second_mmapper_rsx_io_backing(ea,io_page)){
        const auto i=(ea-*second_mmapper_map_base_)/io_page;
        return i<second_rsx_io_.size()?&second_rsx_io_[static_cast<std::size_t>(i)]:nullptr;
    }
    return nullptr;
}
std::uint16_t* Memory::rsx_reverse_slot(std::uint64_t ea) noexcept {
    return const_cast<std::uint16_t*>(std::as_const(*this).rsx_reverse_slot(ea));
}
RsxIoResult Memory::map_rsx_io(std::uint64_t io,std::uint64_t ea,std::uint64_t size) noexcept {
    if(!has_rsx_context() || !size || (io|ea|size)&(io_page-1) ||
       io>=rsx_io_limit || size>rsx_io_limit-io || !rsx_io_backing(ea,size))
        return RsxIoResult::invalid;
    const auto io_first=static_cast<std::size_t>(io/io_page),count=static_cast<std::size_t>(size/io_page);
    // Validate all associations before either direction changes. The model
    // accepts new, disjoint pages and identical idempotent mappings only.
    for(std::size_t i=0;i<count;++i) {
        const auto addr=static_cast<std::uint32_t>(ea+i*io_page);
        const auto* reverse=rsx_reverse_slot(addr);
        if(!reverse)return RsxIoResult::invalid;
        if((rsx_ea_[io_first+i] && rsx_ea_[io_first+i]!=addr) ||
           (*reverse!=io_unmapped && *reverse!=io_first+i))
            return RsxIoResult::conflict;
    }
    for(std::size_t i=0;i<count;++i) {
        const auto addr=static_cast<std::uint32_t>(ea+i*io_page);
        rsx_ea_[io_first+i]=addr;
        *rsx_reverse_slot(addr)=static_cast<std::uint16_t>(io_first+i);
    }
    return RsxIoResult::ready;
}
RsxIoResult Memory::unmap_rsx_io(std::uint64_t io,std::uint64_t size) noexcept {
    if(!has_rsx_context() || !size || (io|size)&(io_page-1) ||
       io>=rsx_io_limit || size>rsx_io_limit-io) return RsxIoResult::invalid;
    const auto first=static_cast<std::size_t>(io/io_page),count=static_cast<std::size_t>(size/io_page);
    // Validate both directions before any mutation, including mixed
    // disjoint ranges backed by the heap and the second mapper.
    for(std::size_t i=0;i<count;++i) {
        const auto ea=rsx_ea_[first+i];
        if(ea){
            const auto* reverse=rsx_reverse_slot(ea);
            if(!reverse||*reverse!=first+i)return RsxIoResult::invalid;
        }
    }
    for(std::size_t i=0;i<count;++i) {
        const auto ea=rsx_ea_[first+i];
        if(ea)*rsx_reverse_slot(ea)=io_unmapped;
        rsx_ea_[first+i]=0;
    }
    return RsxIoResult::ready;
}
std::optional<std::uint32_t> Memory::read_rsx_io_word(std::uint64_t io) const noexcept {
    if(!has_rsx_context() || io>=rsx_io_limit || (io&3))return {};
    const auto slot=static_cast<std::size_t>(io/io_page);
    const auto ea=rsx_ea_[slot];
    const auto* reverse=rsx_reverse_slot(ea);
    if(!ea || !reverse || *reverse!=slot)return {};
    const auto address=std::uint64_t{ea}+(io&(io_page-1));
    if(!covers(address,4))return {};
    return static_cast<std::uint32_t>(read(address,4)); // live guest backing, no snapshot
}
std::optional<std::uint32_t> Memory::rsx_io_offset(std::uint64_t ea) const noexcept {
    if(!has_rsx_context())return {};
    const auto page_ea=ea&~std::uint64_t{io_page-1};
    const auto* reverse=rsx_reverse_slot(page_ea);
    if(!reverse || *reverse==io_unmapped || *reverse>=rsx_ea_.size() || rsx_ea_[*reverse]!=page_ea)return {};
    return static_cast<std::uint32_t>(*reverse*io_page+(ea&(io_page-1)));
}
bool Memory::rsx_io_pins_allocation(std::uint64_t start) const noexcept {
    if(start<arena_base || start>=arena_base+page*heap_pages_ || start%page)return false;
    const auto i=static_cast<std::size_t>((start-arena_base)/page);
    const auto n=ownership_[i];
    if(!n || n==allocation_tail || n>heap_pages_-i)return false;
    for(std::size_t j=i;j<i+n;++j)
        if(rsx_io_[j/(io_page/page)]!=io_unmapped)return true;
    return false;
}
bool Memory::map_rsx_context() {
    static_assert(rsx_context_base>=rsx_device_base+rsx_device_bytes);
    static_assert(rsx_context_base+rsx_context_bytes<=rsx_local_base);
    if(bytes_.size()>arena_base || rsx_local_.empty() || !rsx_context_.empty()) return false;
    try { rsx_context_.resize(rsx_context_bytes); } catch(const std::bad_alloc&) {return false;}
    return true;
}
bool Memory::free_rsx_context() noexcept {
    if(rsx_context_.empty())return false;
    clear_rsx_io();std::vector<std::uint8_t>().swap(rsx_context_);return true;
}
bool Memory::map_rsx_device() {
    if(bytes_.size()>arena_base) return false;
    if(!rsx_device_.empty()) return true; // idempotent, preserve guest bytes
    try { rsx_device_.resize(rsx_device_bytes); } catch(const std::bad_alloc&) { return false; }
    return true;
}
bool Memory::allocate_rsx_local(std::uint64_t length) {
    static_assert(std::uint64_t{rsx_local_base}+rsx_local_limit<=stack_begin-stack_guard);
    static_assert(std::uint64_t{rsx_device_base}+rsx_device_bytes<=rsx_local_base);
    static_assert(arena_base+page*large_pages<=rsx_device_base);
    if(bytes_.size()>arena_base || !rsx_local_.empty() || !length ||
       length%rsx_device_bytes || length>rsx_local_limit) return false;
    try {rsx_local_.resize(static_cast<std::size_t>(length));} catch(const std::bad_alloc&) {return false;}
    return true;
}
bool Memory::free_rsx_local() noexcept {
    if(rsx_local_.empty() || !rsx_context_.empty()) return false;
    std::vector<std::uint8_t>().swap(rsx_local_);
    return true;
}
void Memory::close_rsx_resources() noexcept {
    (void)free_rsx_context();
    (void)free_rsx_local();
    std::vector<std::uint8_t>().swap(rsx_device_);
}
bool Memory::map_main_stack(std::uint32_t bytes) {
    static_assert(stack_begin-stack_guard>arena_base+page*large_pages && !(initial_sp&15));
    if(!main_stack_.empty() || bytes_.size()>arena_base || (bytes!=stack_bytes && bytes!=0x10000u)) return false;
    try { main_stack_.resize(bytes); } catch (const std::bad_alloc&) { return false; }
    minimum_data_address_=stack_guard;
    return true;
}
bool Memory::enable_third_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=3;return true;
}
bool Memory::enable_fourth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=4;return true;
}
bool Memory::enable_fifth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=5;return true;
}
bool Memory::enable_sixth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=6;return true;
}
bool Memory::enable_seventh_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=7;return true;
}
bool Memory::enable_eighth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=8;return true;
}
bool Memory::enable_ninth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=9;return true;
}
bool Memory::enable_tenth_worker_slot() noexcept {
    if(worker_slot_limit_!=2)return false;
    for(std::size_t i=0;i<worker_slots;++i)if(!worker_stack_[i].empty() || !worker_tls_[i].empty())return false;
    worker_slot_limit_=10;return true;
}
bool Memory::map_worker_thread(std::span<const std::uint8_t> image,std::size_t memsz,std::size_t slot) {
    if(slot>=worker_slot_limit_ || main_stack_.empty() || !worker_stack_[slot].empty() || !worker_tls_[slot].empty() || !memsz || memsz>worker_tls_limit || image.size()>memsz)return false;
    try {
        std::vector<std::uint8_t> stack(worker_stack_bytes),tls(worker_tls_system+memsz);
        std::copy(image.begin(),image.end(),tls.begin()+worker_tls_system);
        worker_stack_[slot].swap(stack);worker_tls_[slot].swap(tls);
        return true;
    } catch(const std::bad_alloc&) { return false; }
}
bool Memory::free_worker_thread(std::size_t slot) noexcept {
    if(slot>=worker_slot_limit_ || worker_stack_[slot].empty() || worker_tls_[slot].empty())return false;
    std::vector<std::uint8_t>().swap(worker_stack_[slot]);
    std::vector<std::uint8_t>().swap(worker_tls_[slot]);return true;
}
bool Memory::release_worker_tls(std::size_t slot) noexcept {
    if(slot>=worker_slot_limit_ || worker_stack_[slot].empty() || worker_tls_[slot].empty())return false;
    std::vector<std::uint8_t>().swap(worker_tls_[slot]);return true;
}
bool Memory::reap_worker_stack(std::size_t slot) noexcept {
    if(slot>=worker_slot_limit_ || worker_stack_[slot].empty() || !worker_tls_[slot].empty())return false;
    std::vector<std::uint8_t>().swap(worker_stack_[slot]);return true;
}
bool Memory::covers_worker(std::uint64_t a,std::uint64_t n) const noexcept {
    for(std::size_t i=0;i<worker_slots;++i)
        if(covers_region(worker_stack_[i],worker_stack_at(i),a,n) ||
           covers_region(worker_tls_[i],worker_tls_at(i),a,n))return true;
    return false;
}
bool Memory::covers_stack(std::uint64_t a,std::uint64_t n) const noexcept {
    if(main_stack_.empty() || a<main_stack_begin()) return false;
    const auto offset=a-main_stack_begin();
    return offset<=main_stack_.size() && n<=main_stack_.size()-offset;
}
bool Memory::covers_heap(std::uint64_t a, std::uint64_t n) const noexcept {
    if (a < arena_base) return false;
    const auto off = a - arena_base;
    if (n == 0) { // empty ranges also fit at the exact end of a live span
        if (off > heap_.size() || heap_.empty()) return false;
        return (off < heap_.size() && ownership_[static_cast<std::size_t>(off / page)]) ||
               (off && ownership_[static_cast<std::size_t>((off - 1) / page)]);
    }
    if (off >= heap_.size() || n > heap_.size() - off) return false;
    for (auto i = off / page; i <= (off + n - 1) / page; ++i)
        if (!ownership_[static_cast<std::size_t>(i)]) return false;
    return true;
}
std::uint64_t Memory::data_prefix(std::uint64_t a, std::uint64_t limit, bool write) const noexcept {
    if (!a || a<minimum_data_address_ || a > UINT32_MAX || !limit) return 0;
    // The compact thread's primary stack is a guest-readable/writable data
    // allocation and not executable. Never extend a buffer across its guard.
    if (!main_stack_.empty() && a>=main_stack_begin() && a<stack_end)
        return std::min<std::uint64_t>(limit,stack_end-a);
    for(std::size_t i=0;i<worker_slots;++i){
        if(covers_region(worker_stack_[i],worker_stack_at(i),a,1))
            return std::min<std::uint64_t>(limit,worker_stack_at(i)+worker_stack_bytes-a);
        if(covers_region(worker_tls_[i],worker_tls_at(i),a,1))
            return std::min<std::uint64_t>(limit,worker_tls_[i].size()-(a-worker_tls_at(i)));
    }
    if(covers_region(rsx_context_,rsx_context_base,a,1))
        return std::min<std::uint64_t>(limit,rsx_context_.size()-(a-rsx_context_base));
    if(covers_region(rsx_device_,rsx_device_base,a,1))
        return std::min<std::uint64_t>(limit,rsx_device_.size()-(a-rsx_device_base));
    if(covers_region(rsx_local_,rsx_local_base,a,1))
        return std::min<std::uint64_t>(limit,rsx_local_.size()-(a-rsx_local_base));
    if(const auto* sparse=sparse_region(a,1)){
        if(write && !sparse->writable)return 0;
        return std::min<std::uint64_t>(limit,sparse->bytes.size()-(a-sparse->begin));
    }
    limit=std::min<std::uint64_t>(limit, (std::uint64_t{1}<<32)-a);
    if (a < bytes_.size()) {
        limit=std::min<std::uint64_t>(limit, bytes_.size()-a);
        const auto& segments=write?image_writable_:image_readable_;
        auto cur=a;
        for (const auto& seg : segments) {
            if (seg.begin>cur) break;
            if (cur-seg.begin>=seg.length) continue;
            cur+=std::min(limit-(cur-a),seg.length-(cur-seg.begin));
            if (cur-a==limit) break;
        }
        return cur-a;
    }
    if (a<arena_base || a-arena_base>=heap_.size()) return 0;
    auto off=a-arena_base;
    const auto stop=off+std::min<std::uint64_t>(limit,heap_.size()-off);
    while (off<stop && ownership_[static_cast<std::size_t>(off/page)]!=0)
        off+=std::min<std::uint64_t>(stop-off,page-off%page);
    return off-(a-arena_base);
}
std::optional<std::uint64_t> Memory::nul_within(std::uint64_t a, std::uint64_t n) const noexcept {
    if (!n || data_prefix(a,n,false)!=n) return {};
    const auto* start=data_at(a);
    const auto* found=static_cast<const std::uint8_t*>(std::memchr(start,0,static_cast<std::size_t>(n)));
    return found?std::optional{static_cast<std::uint64_t>(found-start)}:std::nullopt;
}
bool Memory::valid_output(std::uint64_t a, unsigned width) const noexcept {
    if (!a || (width != 4 && width != 8) || a % width || a > UINT32_MAX) return false;
    if (a<minimum_data_address_) return false;
    if (covers_heap(a, width) || covers_stack(a,width) || covers_worker(a,width) ||
        covers_region(rsx_context_,rsx_context_base,a,width) || covers_region(rsx_device_,rsx_device_base,a,width) || covers_region(rsx_local_,rsx_local_base,a,width)) return true;
    if(const auto* sparse=sparse_region(a,width))return sparse->writable;
    if (a >= bytes_.size() || width > bytes_.size() - a) return false;
    for (const auto& r : image_writable_) {
        if (a >= r.begin && a - r.begin < r.length && width <= r.length - (a - r.begin)) return true;
    }
    return false;
}
bool Memory::enable_large_user_arena() noexcept {
    // Explicit before any user allocation or guest startup mapping.
    // No resize of live allocations, mappings or stack; default is unchanged.
    if(heap_pages_!=default_pages || bytes_.size()>arena_base || !heap_.empty() ||
       !main_stack_.empty() || !rsx_device_.empty() || !rsx_local_.empty() || !rsx_context_.empty())return false;
    heap_pages_=large_pages;
    clear_rsx_io();
    return true;
}
bool Memory::enable_extended_mmapper_quota() noexcept {
    if(extended_mmapper_quota_ || heap_pages_!=large_pages || !heap_.empty() ||
       !main_stack_.empty() || sparse_initial_tls_active_ || !mmapper_object_backing_.empty() ||
       !second_mmapper_backing_.empty() || !rsx_device_.empty() || !rsx_local_.empty() || !rsx_context_.empty())return false;
    extended_mmapper_quota_=true;return true;
}
bool Memory::enable_large_mmapper_quota() noexcept {
    if(!enable_extended_mmapper_quota())return false;
    large_mmapper_quota_=true;return true;
}
bool Memory::enable_second_mmapper_rsx_io() noexcept {
    if(second_mmapper_rsx_io_enabled_ || !extended_mmapper_quota_ || !main_stack_.empty() ||
       sparse_initial_tls_active_ || !mmapper_object_backing_.empty() || !second_mmapper_backing_.empty() ||
       !rsx_context_.empty() || !rsx_device_.empty() || !rsx_local_.empty())return false;
    second_mmapper_rsx_io_enabled_=true;return true;
}
bool Memory::allocate_mmapper_object(std::uint64_t size) noexcept {
    // Exact one bounded physical object. Private eager host backing
    // and quota are committed together; no guest EA is installed.
    if(!sparse_initial_tls_active_ || !mmapper_object_backing_.empty() ||
       size!=mmapper_object_bytes || user_memory_size().available<size)return false;
    try{
        std::vector<std::uint8_t> staged(static_cast<std::size_t>(size),0);
        staged.swap(mmapper_object_backing_);
    }catch(const std::bad_alloc&){return false;}
    return true;
}
bool Memory::map_mmapper_object(std::uint64_t base) noexcept {
    if(mmapper_mapped_ || base!=mmapper_map_base || !sparse_initial_tls_active_ ||
       mmapper_object_backing_.size()!=mmapper_object_bytes || covers(base,1) ||
       covers(base+mmapper_object_bytes-1,1))return false;
    mmapper_mapped_=true; // no allocation, same physically charged backing
    return true;
}
bool Memory::unmap_single_mmapper_object(std::uint64_t base) noexcept {
    if(base!=mmapper_map_base || !mmapper_mapped_ || mmapper_object_backing_.size()!=mmapper_object_bytes ||
       second_mmapper_map_base_ || !second_mmapper_backing_.empty())return false;
    for(auto ea:rsx_ea_)if(ea>=mmapper_map_base && ea<mmapper_map_base+mmapper_object_bytes)return false;
    mmapper_mapped_=false; // physical handle and quota deliberately survive unmap
    return true;
}
bool Memory::free_unmapped_single_mmapper_object() noexcept {
    if(mmapper_mapped_ || mmapper_object_backing_.size()!=mmapper_object_bytes ||
       second_mmapper_map_base_ || !second_mmapper_backing_.empty())return false;
    for(auto ea:rsx_ea_)if(ea>=mmapper_map_base && ea<mmapper_map_base+mmapper_object_bytes)return false;
    std::vector<std::uint8_t>().swap(mmapper_object_backing_);
    return true;
}
bool Memory::allocate_second_mmapper_object(std::uint64_t size) noexcept {
    if(!extended_mmapper_quota_ || !sparse_initial_tls_active_ || !mmapper_mapped_ ||
       mmapper_object_backing_.size()!=mmapper_object_bytes || !second_mmapper_backing_.empty() ||
       !size || size%mmapper_object_bytes || size>user_memory_size().available)return false;
    try {
        std::vector<std::uint8_t> staged(static_cast<std::size_t>(size),0);
        staged.swap(second_mmapper_backing_);
    }catch(const std::bad_alloc&){return false;}
    return true;
}
std::optional<std::uint32_t> Memory::map_second_mmapper_object(std::uint64_t reservation_base,std::uint64_t reservation_size) noexcept {
    const auto extent=second_mmapper_backing_.size();
    constexpr auto align=mmapper_object_bytes;
    if(!extended_mmapper_quota_ || !sparse_initial_tls_active_ || !mmapper_mapped_ ||
       second_mmapper_map_base_ || !extent || extent%align ||
       reservation_base!=mmapper_map_base || reservation_size%align ||
       reservation_size>arena_base-reservation_base ||
       reservation_size<mmapper_object_backing_.size() || extent>reservation_size)return {};
    const auto limit=reservation_base+reservation_size;
    // Search the admitted private reservation in ascending alignment order.
    // All reservation pages were previously validated inaccessible; the
    // first object's extent is pinned and any unexpectedly accessible
    // candidate page is rejected. No allocation or quota charge here.
    for(auto candidate=reservation_base;candidate<=limit-extent;candidate+=align){
        if(candidate<reservation_base+mmapper_object_backing_.size())continue;
        bool free=true;
        for(auto offset=std::uint64_t{0};offset<extent;offset+=page)
            if(covers(candidate+offset,1)||covers(candidate+offset+page-1,1)){free=false;break;}
        if(!free)continue;
        second_mmapper_map_base_=static_cast<std::uint32_t>(candidate);
        return second_mmapper_map_base_;
    }
    return {};
}
bool Memory::second_mmapper_backing_zeroed() const noexcept {
    return !second_mmapper_backing_.empty() &&
        std::all_of(second_mmapper_backing_.begin(),second_mmapper_backing_.end(),[](auto b){return b==0;});
}
void Memory::close_mmapper_object() noexcept {
    mmapper_mapped_=false;
    // Invalidate only the second object's IO associations before releasing
    // its backing. An unrelated heap route retains its original lifetime.
    if(second_mmapper_map_base_){
        for(std::size_t i=0;i<second_rsx_io_.size();++i){
            const auto io=second_rsx_io_[i];
            if(io!=io_unmapped && io<rsx_ea_.size() && rsx_ea_[io]==*second_mmapper_map_base_+i*io_page)
                rsx_ea_[io]=0;
        }
    }
    second_rsx_io_.fill(io_unmapped);
    second_mmapper_map_base_.reset();
    std::vector<std::uint8_t>().swap(mmapper_object_backing_);
    std::vector<std::uint8_t>().swap(second_mmapper_backing_);
}
bool Memory::mmapper_backing_zeroed() const noexcept {
    return mmapper_object_backing_.size()==mmapper_object_bytes &&
        std::all_of(mmapper_object_backing_.begin(),mmapper_object_backing_.end(),[](auto b){return b==0;});
}
std::uint32_t Memory::allocate_pages(std::uint64_t length, std::uint32_t alignment) {
    if ((alignment != page && alignment != 16 * page) || !length || length % alignment ||
        length > page * heap_pages_ || bytes_.size() > arena_base) return 0;
    const auto count = static_cast<std::uint32_t>(length / page);
    // Keep the ownership span length explicitly bounded before subtracting.
    if (count == 0 || count > heap_pages_ || length>user_memory_size().available) return 0;
    for (std::uint32_t i = 0; i <= heap_pages_ - count; i += alignment / page) {
        const auto first = ownership_.begin() + i;
        if (!std::all_of(first, first + count, [](auto mark) { return mark == 0; })) continue;
        // A host allocation may fail, but not after the guest map has been committed.
        if (heap_.empty()) {
            try { heap_.resize(page * heap_pages_); }
            catch (const std::bad_alloc&) { return 0; }
        }
        std::fill_n(heap_.begin() + i * page, static_cast<std::size_t>(length), 0);
        // Mark the bounded allocation span, then replace the head marker.
        // Unlike a [first + 1, first + count) range, this cannot imply a
        // negative iterator distance for an inferred zero-page allocation.
        std::fill_n(first, count, allocation_tail);
        *first = static_cast<std::uint16_t>(count);
        std::fill_n(ownership_1m_.begin()+i,count,alignment==io_page);
        return arena_base + i * page;
    }
    return 0;
}
void Memory::close_user_pages() noexcept {
    clear_rsx_io();ownership_1m_.fill(false);
    ownership_.fill(0);
    std::vector<std::uint8_t>().swap(heap_);
    close_mmapper_object();
    close_spu_image_backing();
    close_spu_group_context();
}
UserMemorySize Memory::user_memory_size() const noexcept {
    // Shared quota: exact heap allocation pages plus the optional mmapper object;
    // baseline image, MMIO, thread-stack reservations and host memory are not here.
    if (bytes_.size()>arena_base) return {};
    const auto free=std::count(ownership_.begin(),ownership_.begin()+heap_pages_,std::uint16_t{0});
    const auto free_bytes=static_cast<std::uint32_t>(free)*page;
    const auto held=static_cast<std::uint32_t>(mmapper_object_backing_.size()+second_mmapper_backing_.size()+spu_image_backing_.size()+spu_group_context_backing_.size());
    const auto total=large_mmapper_quota_?large_mmapper_quota_bytes:
        extended_mmapper_quota_?extended_mmapper_quota_bytes:heap_pages_*page;
    const auto allocated_heap=heap_pages_*page-free_bytes;
    const auto available=total-allocated_heap;
    return {total,held<=available?available-held:0u};
}
bool Memory::reserve_spu_image_backing(std::span<const std::uint8_t> input) noexcept {
    if(!spu_image_backing_.empty() || input.empty() || input.size()>spu_image_backing_bytes ||
       user_memory_size().available<spu_image_backing_bytes)return false;
    try {
        std::vector<std::uint8_t> staged(spu_image_backing_bytes);
        std::copy(input.begin(),input.end(),staged.begin());
        spu_image_backing_.swap(staged);
    } catch (const std::bad_alloc&) {return false;}
    return true;
}
void Memory::close_spu_image_backing() noexcept {std::vector<std::uint8_t>().swap(spu_image_backing_);}
bool Memory::reserve_spu_group_context(std::uint32_t count) noexcept {
    if(!spu_group_context_backing_.empty() || !count || count>6)return false;
    const auto bytes=count*Spu::local_size;
    if(bytes>user_memory_size().available)return false;
    try {
        std::vector<std::uint8_t> staged(bytes);
        spu_group_context_backing_.swap(staged);
    } catch (const std::bad_alloc&) {return false;}
    return true;
}
void Memory::close_spu_group_context() noexcept {std::vector<std::uint8_t>().swap(spu_group_context_backing_);}
bool Memory::free_pages(std::uint64_t start) noexcept {
    if (start < arena_base || start >= arena_base + page * heap_pages_ || start % page) return false;
    const auto i = static_cast<std::size_t>((start - arena_base) / page);
    const auto n = ownership_[i];
    if (!n || n == allocation_tail || n>heap_pages_-i || rsx_io_pins_allocation(start)) return false;
    std::fill_n(ownership_1m_.begin()+static_cast<std::ptrdiff_t>(i),n,false);
    std::fill_n(ownership_.begin() + static_cast<std::ptrdiff_t>(i), n, 0);
    return true;
}
const std::uint8_t* Memory::data_at(std::uint64_t a) const noexcept {
    if(a<bytes_.size()) return bytes_.data()+static_cast<std::size_t>(a);
    if(covers_first_mmapper(a,1))return mmapper_object_backing_.data()+static_cast<std::size_t>(a-mmapper_map_base);
    if(covers_second_mmapper(a,1))return second_mmapper_backing_.data()+static_cast<std::size_t>(a-*second_mmapper_map_base_);
    if(const auto* sparse=sparse_region(a,1))return sparse->bytes.data()+static_cast<std::size_t>(a-sparse->begin);
    for(std::size_t i=0;i<worker_slots;++i){
        if(covers_region(worker_stack_[i],worker_stack_at(i),a,1))return worker_stack_[i].data()+static_cast<std::size_t>(a-worker_stack_at(i));
        if(covers_region(worker_tls_[i],worker_tls_at(i),a,1))return worker_tls_[i].data()+static_cast<std::size_t>(a-worker_tls_at(i));
    }
    if(a>=stack_begin) return main_stack_.data()+static_cast<std::size_t>(a-main_stack_begin());
    if(covers_region(rsx_local_,rsx_local_base,a,1)) return rsx_local_.data()+static_cast<std::size_t>(a-rsx_local_base);
    if(covers_region(rsx_context_,rsx_context_base,a,1)) return rsx_context_.data()+static_cast<std::size_t>(a-rsx_context_base);
    if(covers_region(rsx_device_,rsx_device_base,a,1)) return rsx_device_.data()+static_cast<std::size_t>(a-rsx_device_base);
    return heap_.data()+static_cast<std::size_t>(a-arena_base);
}
std::uint8_t* Memory::data_at(std::uint64_t a) noexcept {
    return const_cast<std::uint8_t*>(std::as_const(*this).data_at(a));
}
bool Memory::covers(std::uint64_t address, std::uint64_t count) const {
    return (address>=minimum_data_address_ && address<=bytes_.size() && count<=bytes_.size()-address) ||
           (address>=minimum_data_address_ && sparse_region(address,count)) ||
           covers_mmapper(address,count) || covers_heap(address,count) || covers_stack(address,count) || covers_worker(address,count) ||
           covers_region(rsx_context_,rsx_context_base,address,count) ||
           covers_region(rsx_device_,rsx_device_base,address,count) ||
           covers_region(rsx_local_,rsx_local_base,address,count);
}
namespace {
void require_width(unsigned width) {
    if (width != 1 && width != 2 && width != 4 && width != 8) {
        throw std::invalid_argument("unsupported scalar width");
    }
}
}
std::uint64_t Memory::read(std::uint64_t address, unsigned width) const {
    require_width(width);
    if (!covers(address, width)) throw std::out_of_range("guest read");
    const auto* p = data_at(address);
    std::uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) value = (value << 8) | p[i];
    return value;
}
void Memory::write(std::uint64_t address, unsigned width, std::uint64_t value) {
    require_width(width);
    if (!covers(address, width)) throw std::out_of_range("guest write");
    if(const auto* sparse=sparse_region(address,width);sparse && !sparse->writable)
        throw std::out_of_range("guest write to read-only sparse image");
    auto* p = data_at(address);
    for (auto i = width; i != 0; --i) {
        p[i - 1] = static_cast<std::uint8_t>(value);
        value >>= 8;
    }
}
void Memory::copy(std::uint64_t address, std::span<const std::uint8_t> data) {
    if (!covers(address, data.size())) throw std::out_of_range("guest copy");
    if (data.empty()) return;
    if(const auto* sparse=sparse_region(address,data.size());sparse && !sparse->writable)
        throw std::out_of_range("guest copy to read-only sparse image");
    std::copy(data.begin(), data.end(), data_at(address));
}
bool Memory::copy_from(std::uint64_t dst, const Memory& source,
                       std::uint64_t src, std::uint64_t count) noexcept {
    if (!covers(dst, count) || !source.covers(src, count)) return false;
    if (count != 0) {
        const auto* destination_sparse=sparse_region(dst,count);
        const auto* source_sparse=source.sparse_region(src,count);
        // New mapped high segments are PPU/host-HLE data only. Do not
        // accidentally admit an inter-Memory transfer (e.g. SPU DMA)
        // merely because the guest address is now backed.
        if((destination_sparse && !destination_sparse->writable) ||
           (&source!=this && (destination_sparse || source_sparse ||
             covers_mmapper(dst,count) || source.covers_mmapper(src,count) ||
             initial_tls_intersects(dst,count) || source.initial_tls_intersects(src,count))))return false;
        std::memmove(data_at(dst),
                     source.data_at(src),
                     static_cast<std::size_t>(count));
    }
    return true;
}
void Memory::clear(std::uint64_t address, std::uint64_t count) {
    if (!covers(address, count)) throw std::out_of_range("guest clear");
    if (count == 0) return;
    if(const auto* sparse=sparse_region(address,count);sparse && !sparse->writable)
        throw std::out_of_range("guest clear of read-only sparse image");
    std::fill_n(data_at(address), static_cast<std::size_t>(count), 0);
}
std::string_view name(Stop reason) {
    switch (reason) {
    case Stop::running: return "running";
    case Stop::budget: return "budget";
    case Stop::syscall: return "syscall";
    case Stop::timer_wait: return "timer-wait";
    case Stop::unhandled_import: return "unhandled-import";
    case Stop::model_limit: return "model-limit";
    case Stop::channel_fault: return "channel-fault";
    case Stop::channel_wait: return "channel-wait";
    case Stop::guest_exit: return "guest-exit";
    case Stop::unhandled_syscall: return "unhandled-syscall";
    case Stop::signal: return "stop-and-signal";
    case Stop::unsupported: return "unsupported-instruction";
    case Stop::memory: return "memory-fault";
    case Stop::alignment: return "instruction-misaligned";
    }
    return "unknown";
}
} // namespace cellseed

