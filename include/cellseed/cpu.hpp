#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace cellseed {
enum class Stop { running, budget, syscall, signal, unsupported, memory, alignment, guest_exit, unhandled_syscall, channel_fault, timer_wait, model_limit, unhandled_import, channel_wait };
[[nodiscard]] std::string_view name(Stop reason);
struct Result {
    Stop reason;
    std::uint64_t retired;
    std::uint64_t pc;  // stopped instruction; next fetch PC when budget was exhausted
    std::uint32_t opcode;
    std::uint32_t detail = 0;
};

struct GuestRange { std::uint64_t begin, length; };
struct ElfOptions;
struct ElfResult;
struct UserMemorySize { std::uint32_t total, available; };
// Explicit high static image backing; never a heap or device mapping.
// Enforce write permission for these new high regions, both CPU and HLE.
// Existing flat image behavior is unchanged.
struct SparseImageRegion {
    std::uint32_t begin=0;
    bool writable=false;
    std::vector<std::uint8_t> bytes;
};

enum class RsxIoResult { ready, invalid, conflict };
class Memory {
    std::vector<std::uint8_t> bytes_;
    // Baseline flat RAM is separate from the optional, bounded LV2 data arena.
    // 0 = free; start = run length; UINT16_MAX = subsequent page.
    // The active default remains exactly 4 MiB; only an explicit pre-start
    // opt-in selects a bounded 32 MiB user arena.
    static constexpr std::uint32_t arena_base = 0x30000000, page = 0x10000,
        default_pages = 64, large_pages = 512;
    static constexpr std::uint16_t allocation_tail=UINT16_MAX;
    std::uint32_t heap_pages_=default_pages;
    std::array<std::uint16_t,large_pages> ownership_{};
    std::array<bool,large_pages> ownership_1m_{};
    // IO page offset -> guest effective address and a reverse map for the
    // at most 32 1MiB user-heap slots. Zero EA cannot be a valid heap mapping.
    static constexpr std::uint32_t io_page=0x100000,io_slots=256;
    static constexpr std::uint16_t io_unmapped=UINT16_MAX;
    std::array<std::uint32_t,io_slots> rsx_ea_{};
    std::array<std::uint16_t,large_pages*page/io_page> rsx_io_=[]{
        std::array<std::uint16_t,large_pages*page/io_page> slots{};slots.fill(io_unmapped);return slots;
    }();
    // Distinct reverse namespace for explicitly admitted second owned
    // mapper pages. Never derive a heap index from a mapper EA.
    bool second_mmapper_rsx_io_enabled_=false;
    static constexpr std::size_t second_io_slots=160,extended_io_slots=64;
    std::array<std::uint16_t,second_io_slots> second_rsx_io_=[]{
        std::array<std::uint16_t,second_io_slots> slots{};slots.fill(io_unmapped);return slots;
    }();
    [[nodiscard]] const std::uint16_t* rsx_reverse_slot(std::uint64_t ea) const noexcept;
    [[nodiscard]] std::uint16_t* rsx_reverse_slot(std::uint64_t ea) noexcept;
    void clear_rsx_io() noexcept;
    [[nodiscard]] bool covers_1m_heap(std::uint64_t,std::uint64_t) const noexcept;
    std::vector<std::uint8_t> heap_, main_stack_;
    // One explicit mmapper physical object, charged to the same user
    // quota but deliberately without any guest virtual mapping.
    std::vector<std::uint8_t> mmapper_object_backing_;
    bool mmapper_mapped_=false;
    // One immutable, process-owned plaintext SPU image; charged to user quota.
    std::vector<std::uint8_t> spu_image_backing_;
    // Reserved group context backing. No runnable SPU or guest LS mapping yet.
    std::vector<std::uint8_t> spu_group_context_backing_;

    // Explicit experimental physical budget separate from the unchanged
    // 32MiB heap VA capacity. The second object has no guest mapping yet.
    bool extended_mmapper_quota_=false,large_mmapper_quota_=false;
    std::vector<std::uint8_t> second_mmapper_backing_;
    std::optional<std::uint32_t> second_mmapper_map_base_;
    [[nodiscard]] bool covers_first_mmapper(std::uint64_t a,std::uint64_t n) const noexcept {
        return mmapper_mapped_ && covers_region(mmapper_object_backing_,mmapper_map_base,a,n);
    }
    [[nodiscard]] bool covers_second_mmapper(std::uint64_t a,std::uint64_t n) const noexcept {
        return second_mmapper_map_base_ && covers_region(second_mmapper_backing_,*second_mmapper_map_base_,a,n);
    }
    [[nodiscard]] bool covers_mmapper(std::uint64_t a,std::uint64_t n) const noexcept {
        return covers_first_mmapper(a,n)||covers_second_mmapper(a,n);
    }
    std::array<std::vector<std::uint8_t>,10> worker_stack_,worker_tls_;
    std::size_t worker_slot_limit_=2;
    [[nodiscard]] bool covers_worker(std::uint64_t,std::uint64_t) const noexcept;
    std::vector<std::uint8_t> rsx_device_, rsx_local_, rsx_context_;
    [[nodiscard]] static bool covers_region(const std::vector<std::uint8_t>&, std::uint64_t base, std::uint64_t a, std::uint64_t n) noexcept;
    std::uint32_t minimum_data_address_=0; // enable a null-page guard only on compact main startup
    [[nodiscard]] bool covers_stack(std::uint64_t a, std::uint64_t n) const noexcept;
    std::vector<GuestRange> image_writable_, image_readable_;
    // Loader-recorded template, never supplied by a guest or generic
    // sparse allocation API. Only a successfully validated sparse ELF
    // may record it for the separate explicit pre-entry TLS profile.
    struct SparseTlsTemplate {std::uint32_t va,filesz,memsz,alignment;};
    std::optional<SparseTlsTemplate> sparse_tls_template_;
    bool sparse_initial_tls_active_=false;
    friend ElfResult load_elf(std::span<const std::uint8_t>,Memory&,ElfOptions);
    [[nodiscard]] bool initial_tls_intersects(std::uint64_t a,std::uint64_t n) const noexcept {
        return sparse_initial_tls_active_ && n && a<initial_tls_end &&
            (a>=initial_tls_region || n>initial_tls_region-a);
    }
    std::vector<SparseImageRegion> sparse_image_;
    [[nodiscard]] const SparseImageRegion* sparse_region(std::uint64_t,std::uint64_t) const noexcept;

    [[nodiscard]] bool covers_heap(std::uint64_t a, std::uint64_t n) const noexcept;
    // Precondition: covers(a, positive count).
    [[nodiscard]] const std::uint8_t* data_at(std::uint64_t a) const noexcept;
    [[nodiscard]] std::uint8_t* data_at(std::uint64_t a) noexcept;
public:
    // A harness-chosen allocation in the Cell user-stack region, not a platform address promise.
    static constexpr std::uint32_t stack_guard=0x1000, stack_begin=0xd0001000, stack_bytes=0x100000;
    static constexpr std::uint32_t stack_end=stack_begin+stack_bytes, initial_sp=stack_end-0x70;
    // One opt-in owned worker: disjoint 4 KiB stack and bounded TLS block,
    // with unmapped guard pages. These are harness addresses, not PS3 promises.
    static constexpr std::uint32_t worker_stack_begin=stack_end+stack_guard, worker_stack_bytes=0x1000;
    static constexpr std::uint32_t worker_stack_end=worker_stack_begin+worker_stack_bytes;
    static constexpr std::uint32_t worker_tls_base=worker_stack_end+stack_guard, worker_tls_system=0x30;
    static constexpr std::uint32_t worker_tls_data=worker_tls_base+worker_tls_system, worker_tls_tp=worker_tls_data+0x7000;
    static constexpr std::uint32_t worker_tls_limit=0x1000;
    static constexpr std::size_t worker_slots=10;
    static constexpr std::uint32_t worker_slot_stride=0x10000;
    [[nodiscard]] static constexpr std::uint32_t worker_stack_at(std::size_t slot) noexcept {
        return worker_stack_begin+static_cast<std::uint32_t>(slot)*worker_slot_stride;
    }
    [[nodiscard]] static constexpr std::uint32_t worker_tls_at(std::size_t slot) noexcept {
        return worker_tls_base+static_cast<std::uint32_t>(slot)*worker_slot_stride;
    }
    [[nodiscard]] static constexpr std::uint32_t worker_tp_at(std::size_t slot) noexcept {
        return worker_tls_tp+static_cast<std::uint32_t>(slot)*worker_slot_stride;
    }
    [[nodiscard]] bool enable_third_worker_slot() noexcept;
    [[nodiscard]] bool enable_fourth_worker_slot() noexcept;
    [[nodiscard]] bool enable_fifth_worker_slot() noexcept;
    [[nodiscard]] bool enable_sixth_worker_slot() noexcept;
    [[nodiscard]] bool enable_seventh_worker_slot() noexcept;
    [[nodiscard]] bool enable_eighth_worker_slot() noexcept;
    [[nodiscard]] bool enable_ninth_worker_slot() noexcept;
    [[nodiscard]] bool enable_tenth_worker_slot() noexcept;
    [[nodiscard]] bool map_worker_thread(std::span<const std::uint8_t> image,std::size_t memsz,std::size_t slot=0);
    [[nodiscard]] bool free_worker_thread(std::size_t slot=0) noexcept;
    [[nodiscard]] bool release_worker_tls(std::size_t slot) noexcept;
    [[nodiscard]] bool reap_worker_stack(std::size_t slot) noexcept;
    [[nodiscard]] static constexpr bool worker_address(std::uint64_t a,std::size_t slot) noexcept {
        return slot<worker_slots && a>=worker_stack_at(slot) &&
            a<std::uint64_t{worker_tls_at(slot)}+worker_tls_system+worker_tls_limit;
    }
    // Separate data-only regions: never executable, never billed to user RAM.
    // 0x60000000 is a chosen guest address, not a physical MMIO aperture.
    static constexpr std::uint32_t rsx_device_base=0x60000000, rsx_device_bytes=0x100000;
    static constexpr std::uint32_t rsx_local_base=0xc0000000, rsx_local_limit=0x10000000;
    static constexpr std::uint32_t rsx_context_base=rsx_device_base+rsx_device_bytes;
    static constexpr std::uint32_t rsx_context_bytes=3*rsx_device_bytes;
    static constexpr std::uint32_t rsx_io_limit=io_slots*io_page;
    [[nodiscard]] RsxIoResult map_rsx_io(std::uint64_t io,std::uint64_t ea,std::uint64_t size) noexcept;
    [[nodiscard]] RsxIoResult unmap_rsx_io(std::uint64_t io,std::uint64_t size) noexcept;
    [[nodiscard]] std::optional<std::uint32_t> read_rsx_io_word(std::uint64_t io) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> rsx_io_offset(std::uint64_t ea) const noexcept;
    [[nodiscard]] bool second_mmapper_rsx_io_backing(std::uint64_t ea,std::uint64_t size) const noexcept {
        if(!second_mmapper_rsx_io_enabled_ || !size || ((ea|size)&(io_page-1)) ||
           !covers_second_mmapper(ea,size))return false;
        // The entire span must fit the bounded reverse namespace as well
        // as the live allocation; the older 64MiB quota stays unchanged.
        const auto limit=(large_mmapper_quota_?second_io_slots:extended_io_slots)*io_page;
        const auto offset=ea-*second_mmapper_map_base_;
        return offset<limit && size<=limit-offset;
    }
    [[nodiscard]] bool rsx_io_backing(std::uint64_t ea,std::uint64_t size) const noexcept {
        return covers_1m_heap(ea,size)||second_mmapper_rsx_io_backing(ea,size);
    }
    [[nodiscard]] bool rsx_io_pins_allocation(std::uint64_t address) const noexcept;
    [[nodiscard]] bool map_rsx_context();
    [[nodiscard]] bool free_rsx_context() noexcept;
    [[nodiscard]] bool has_rsx_context() const noexcept {return !rsx_context_.empty();}
    [[nodiscard]] bool map_rsx_device();
    [[nodiscard]] bool allocate_rsx_local(std::uint64_t bytes);
    [[nodiscard]] bool free_rsx_local() noexcept;
    void close_rsx_resources() noexcept;
    [[nodiscard]] bool has_rsx_device() const noexcept { return !rsx_device_.empty(); }
    [[nodiscard]] std::uint32_t rsx_local_size() const noexcept { return static_cast<std::uint32_t>(rsx_local_.size()); }
    // Create one fresh, NX primary stack. Returns false on unsupported mapping/reinitialization.
    [[nodiscard]] bool map_main_stack(std::uint32_t bytes=stack_bytes);
    [[nodiscard]] std::uint32_t main_stack_begin() const noexcept {return stack_end-static_cast<std::uint32_t>(main_stack_.size());}
    explicit Memory(std::size_t length) : bytes_(length) {}
    // Explicit pre-start high image profile. Bounds exclude the low flat
    // image, owned user arena, device mappings and stack. Each range is a
    // separately backed, non-executable region, never a giant mapped hole.
    static constexpr std::uint32_t sparse_image_begin=0x10000000u,sparse_image_end=0x20000000u;
    static constexpr std::uint32_t sparse_image_bytes_limit=0x1000000u;
    static constexpr std::size_t sparse_image_region_limit=8;
    // Same reserved flat slot as the existing import-initialized TLS,
    // but no new mappings. Only this pre-entry profile marks it NX and
    // denies cross-Memory transfer into/out of the reserved extent.
    static constexpr std::uint32_t initial_tls_region=0x1fd0000u,initial_tls_end=0x1fe0000u;
    static constexpr std::uint32_t initial_tls_data=initial_tls_region+0x1000u;
    static constexpr std::uint32_t initial_tls_system=0x30u,initial_tls_tp=initial_tls_data+0x7000u;
    [[nodiscard]] bool prepare_sparse_initial_tls(std::uint32_t va,std::uint32_t filesz,std::uint32_t memsz) noexcept;
    [[nodiscard]] bool sparse_initial_tls_active() const noexcept {return sparse_initial_tls_active_;}
    // Ownership inspection only: does not grant generic HLE output/span access.
    [[nodiscard]] bool owned_initial_tls_range(std::uint64_t a,std::uint64_t n) const noexcept {
        if(!sparse_initial_tls_active_ || !sparse_tls_template_ || !n || a<initial_tls_data)return false;
        const auto off=a-initial_tls_data;const auto size=sparse_tls_template_->memsz;
        return off<size && n<=size-off;
    }
    [[nodiscard]] bool install_sparse_image(std::vector<SparseImageRegion>&&) noexcept;
    [[nodiscard]] bool has_sparse_image() const noexcept {return !sparse_image_.empty();}
    [[nodiscard]] bool covers_sparse_image(std::uint64_t a,std::uint64_t n) const noexcept {
        return sparse_region(a,n)!=nullptr;
    }
    [[nodiscard]] bool writable_sparse_range(std::uint64_t a,std::uint64_t n) const noexcept {
        const auto* region=sparse_region(a,n);
        return n && region && region->writable;
    }
    [[nodiscard]] bool matches_sparse_image(std::uint64_t a,std::uint64_t n,bool writable) const noexcept {
        const auto* region=sparse_region(a,n);
        return region && a==region->begin && n==region->bytes.size() && region->writable==writable;
    }
    // Extent for loading the static image; excludes the separate data-only heap.
    void set_image_writable(std::vector<GuestRange> ranges) noexcept { image_writable_.swap(ranges); }
    void set_image_readable(std::vector<GuestRange> ranges) noexcept { image_readable_.swap(ranges); }
    // HLE byte-buffer permissions, independent of the legacy flat CPU memory model.
    // Count accessible consecutive bytes, up to limit. ELF ranges are address-sorted.
    [[nodiscard]] std::uint64_t data_prefix(std::uint64_t a, std::uint64_t limit, bool write) const noexcept;
    // Search only inside an already readable, explicitly bounded guest extent.
    [[nodiscard]] std::optional<std::uint64_t> nul_within(std::uint64_t a, std::uint64_t n) const noexcept;
    [[nodiscard]] bool valid_output(std::uint64_t a, unsigned width) const noexcept;
    // Explicit single startup selection; ordinary processes retain 4 MiB.
    [[nodiscard]] bool enable_large_user_arena() noexcept;
    static constexpr std::uint32_t extended_mmapper_quota_bytes=64u*1024u*1024u;
    [[nodiscard]] bool enable_extended_mmapper_quota() noexcept;
    // Explicit host test budget for large public sample memory operations;
    // not a physical PS3 available-RAM claim. Old 64 MiB opt-in is unchanged.
    static constexpr std::uint32_t large_mmapper_quota_bytes=static_cast<std::uint32_t>(second_io_slots)*io_page;
    [[nodiscard]] bool enable_large_mmapper_quota() noexcept;
    [[nodiscard]] bool enable_second_mmapper_rsx_io() noexcept;
    [[nodiscard]] bool extended_mmapper_quota_enabled() const noexcept {return extended_mmapper_quota_;}
    // Returns a nonzero guest address; never a host pointer or exceeds the selected cap.
    [[nodiscard]] std::uint32_t allocate_pages(std::uint64_t length, std::uint32_t alignment);
    // Terminate this process' virtual allocations; the static image is kept for diagnostics.
    void close_user_pages() noexcept;
    [[nodiscard]] UserMemorySize user_memory_size() const noexcept;
    static constexpr std::size_t spu_image_backing_bytes=0x10000;
    [[nodiscard]] bool reserve_spu_image_backing(std::span<const std::uint8_t>) noexcept;
    void close_spu_image_backing() noexcept;
    [[nodiscard]] std::span<const std::uint8_t> spu_image_backing() const noexcept {return spu_image_backing_;}
    [[nodiscard]] bool reserve_spu_group_context(std::uint32_t count) noexcept;
    void close_spu_group_context() noexcept;
    [[nodiscard]] std::span<const std::uint8_t> spu_group_context_backing() const noexcept {return spu_group_context_backing_;}
    static constexpr std::uint32_t mmapper_object_bytes=0x100000u,mmapper_map_base=0x20000000u;
    [[nodiscard]] bool map_mmapper_object(std::uint64_t base) noexcept;
    [[nodiscard]] bool unmap_single_mmapper_object(std::uint64_t base) noexcept;
    [[nodiscard]] bool free_unmapped_single_mmapper_object() noexcept;
    [[nodiscard]] bool mmapper_mapped() const noexcept {return mmapper_mapped_;}
    // Explicit owner-only validated span of the first RW physical mapping.
    // Does not change generic HLE valid_output/data_prefix permissions.
    [[nodiscard]] bool owned_first_mmapper_range(std::uint64_t address,std::uint64_t bytes) const noexcept {
        return bytes && covers_first_mmapper(address,bytes);
    }
    [[nodiscard]] bool allocate_mmapper_object(std::uint64_t size) noexcept;
    [[nodiscard]] bool allocate_second_mmapper_object(std::uint64_t size) noexcept;
    [[nodiscard]] std::optional<std::uint32_t> map_second_mmapper_object(std::uint64_t reservation_base,std::uint64_t reservation_size) noexcept;
    [[nodiscard]] std::optional<std::uint32_t> second_mmapper_map_base() const noexcept {return second_mmapper_map_base_;}
    [[nodiscard]] std::size_t second_mmapper_backing_size() const noexcept {return second_mmapper_backing_.size();}
    [[nodiscard]] bool second_mmapper_backing_zeroed() const noexcept;
    void close_mmapper_object() noexcept;
    [[nodiscard]] std::size_t mmapper_backing_size() const noexcept {return mmapper_object_backing_.size();}
    [[nodiscard]] bool mmapper_backing_zeroed() const noexcept;
    [[nodiscard]] bool free_pages(std::uint64_t start) noexcept;
    [[nodiscard]] std::size_t size() const { return bytes_.size(); }
    // Diagnostic comparison of the primary flat byte extent only. SPU
    // local stores have no mapped auxiliary regions; this compares every
    // LS byte without exposing raw storage or creating guest access.
    [[nodiscard]] bool flat_bytes_equal(const Memory& other) const noexcept {return bytes_==other.bytes_;}
    [[nodiscard]] bool covers(std::uint64_t address, std::uint64_t count) const;
    // Instruction fetch uses one range check and fixed-width big-endian assembly.
    [[nodiscard]] bool fetch32(std::uint64_t address, std::uint32_t& word) const noexcept {
        if (address < minimum_data_address_ || address > bytes_.size() || bytes_.size() - address < 4) return false;
        if(initial_tls_intersects(address,4))return false;
        const auto* p = bytes_.data() + static_cast<std::size_t>(address);
        word = (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16)
             | (std::uint32_t{p[2]} << 8) | std::uint32_t{p[3]};
        return true;
    }
    [[nodiscard]] std::uint64_t read(std::uint64_t address, unsigned width) const;
    void write(std::uint64_t address, unsigned width, std::uint64_t value);
    void copy(std::uint64_t address, std::span<const std::uint8_t> data);
    // Check both ranges completely before copying raw bytes, with no possible partial copy.
    [[nodiscard]] bool copy_from(std::uint64_t dst, const Memory& source,
                                 std::uint64_t src, std::uint64_t count) noexcept;
    void clear(std::uint64_t address, std::uint64_t count);
};

// Explicit host-owned monotonically injected timebase, not wall time or
// instruction-derived timing. Serialized mutation between run() slices.
// A bounded reference epoch never wraps UINT64_MAX; new epoch = new owner.
class TimebaseReference {
    std::uint64_t tick_;
public:
    explicit TimebaseReference(std::uint64_t initial=0) noexcept : tick_(initial) {}
    TimebaseReference(const TimebaseReference&)=delete;
    TimebaseReference& operator=(const TimebaseReference&)=delete;
    [[nodiscard]] std::uint64_t tick() const noexcept {return tick_;}
    [[nodiscard]] bool advance_to(std::uint64_t tick) noexcept {
        if(tick<tick_)return false;
        tick_=tick;return true;
    }
};

class Ppu {
    std::shared_ptr<const TimebaseReference> timebase_reference_;
public:
    // One explicit owner binding, no implicit host clock or owner replacement.
    [[nodiscard]] bool enable_timebase_reference(std::shared_ptr<const TimebaseReference> owner) noexcept {
        if(!owner || timebase_reference_)return false;
        timebase_reference_=owner;return true;
    }
    [[nodiscard]] const auto& timebase_reference() const noexcept {return timebase_reference_;}
    struct MfocrfPending {
        std::uint64_t next_pc=0;
        std::uint32_t target=0,defined_mask=0;
        bool operator==(const MfocrfPending&) const = default;
    };
private:
    // Explicit representative for architecturally undefined bits. While
    // pending, only a fully defined RLWINM same-register consumer is admitted.
    bool mfocrf_model_enabled_=false,mfocrf_undefined_representative_used_=false;
    std::optional<MfocrfPending> mfocrf_pending_;
    // Host-selected model, never a guest-controlled bit. Sticky for the CPU
    // lifetime (copies retain it); exact hardware estimate path is default.
    bool analytical_vrsqrte_enabled_=false,uncalibrated_vrsqrte_used_=false;
    bool analytical_vrefp_enabled_=false,uncalibrated_vrefp_used_=false;
public:
    [[nodiscard]] bool enable_mfocrf_defined_mask() noexcept {
        if(mfocrf_model_enabled_)return false;
        mfocrf_model_enabled_=true;return true;
    }
    [[nodiscard]] bool mfocrf_defined_mask_enabled() const noexcept {return mfocrf_model_enabled_;}
    [[nodiscard]] bool mfocrf_undefined_representative_used() const noexcept {return mfocrf_undefined_representative_used_;}
    [[nodiscard]] const auto& mfocrf_pending() const noexcept {return mfocrf_pending_;}
    [[nodiscard]] bool enable_analytical_vrefp() noexcept {
        if(analytical_vrefp_enabled_)return false;
        analytical_vrefp_enabled_=true;return true;
    }
    [[nodiscard]] bool analytical_vrefp_enabled() const noexcept {return analytical_vrefp_enabled_;}
    [[nodiscard]] bool uncalibrated_vrefp_used() const noexcept {return uncalibrated_vrefp_used_;}
    [[nodiscard]] bool enable_analytical_vrsqrte() noexcept {
        if(analytical_vrsqrte_enabled_)return false;
        analytical_vrsqrte_enabled_=true;return true;
    }
    [[nodiscard]] bool analytical_vrsqrte_enabled() const noexcept {return analytical_vrsqrte_enabled_;}
    [[nodiscard]] bool uncalibrated_vrsqrte_used() const noexcept {return uncalibrated_vrsqrte_used_;}
    std::array<std::uint64_t, 32> gpr{};
    std::array<std::uint64_t, 32> fpr{}; // guest binary64 bits, not host FP values
    using Vector = std::array<std::uint8_t,16>; // byte 0 is most significant (guest big endian)
    std::array<Vector,32> vr{};
    std::uint32_t vscr = 0;
    std::uint64_t pc = 0, lr = 0, ctr = 0;
    std::uint32_t cr = 0, xer = 0, fpscr = 0;
    [[nodiscard]] Result step(Memory& memory);
    [[nodiscard]] Result run(Memory& memory, std::uint64_t budget);
};

class MfcChannels;
// Default preserves the strict proven FESD subset. Explicit opt-in
// selects the SPU ISA-permitted nonpropagation/default QNaN policy
// for positive noncanonical quiet NaNs only; a separately selected
// experimental profile also handles positive signaling NaNs, and a
// separate extensions handle negative noncanonical quiet payloads
// and then sign-only canonical quiet input and negative signaling input.
enum class SpuFesdNanProfile {
    strict, canonicalize_positive_quiet_nan, canonicalize_positive_nan,
    canonicalize_positive_nan_and_negative_quiet_payload,
    canonicalize_positive_nan_and_negative_quiet,
    canonicalize_all_nan
};
// Default refuses reserved upper old-RT carry bits. Experimental
// compatibility profile uses only the architecturally described LSB.
enum class SpuAddxCarryProfile { strict_reserved, low_bit_only_experimental };
// Independent SFX reserved-input compatibility profile; strict by default.
enum class SpuSfxCarryProfile { strict_reserved, low_bit_only_experimental };

class Spu {
    // Standalone default environment: nearest-even in both slices, clear sticky flags.
    std::array<std::uint32_t,4> fpscr_{};
    SpuFesdNanProfile fesd_nan_profile_=SpuFesdNanProfile::strict;
    SpuAddxCarryProfile addx_carry_profile_=SpuAddxCarryProfile::strict_reserved;
    SpuSfxCarryProfile sfx_carry_profile_=SpuSfxCarryProfile::strict_reserved;
    bool sfx_reserved_input_experimental_used_=false;
    friend class MfcChannels;
    [[nodiscard]] Result step_with_channels(MfcChannels* channels);
    [[nodiscard]] Result run_with_channels(std::uint64_t budget, MfcChannels* channels);
public:
    Spu()=default;
    explicit Spu(SpuFesdNanProfile profile) : fesd_nan_profile_(profile) {}
    explicit Spu(SpuAddxCarryProfile profile) : addx_carry_profile_(profile) {}
    explicit Spu(SpuSfxCarryProfile profile) : sfx_carry_profile_(profile) {}
    Spu(SpuAddxCarryProfile addx, SpuSfxCarryProfile sfx) : addx_carry_profile_(addx), sfx_carry_profile_(sfx) {}
    static constexpr std::uint32_t local_size = 256 * 1024;
    using Quad = std::array<std::uint32_t, 4>; // lane 0 is preferred word
    [[nodiscard]] const Quad& floating_status() const noexcept { return fpscr_; }
    [[nodiscard]] bool sfx_reserved_input_experimental_used() const noexcept {return sfx_reserved_input_experimental_used_;}
    Memory local{local_size};
    std::array<Quad, 128> gpr{};
    std::uint32_t pc = 0;
    [[nodiscard]] Result step();
    [[nodiscard]] Result run(std::uint64_t budget);
};
} // namespace cellseed

