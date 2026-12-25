#pragma once

#include "cellseed/cpu.hpp"
#include "cellseed/mfc.hpp"
#include "cellseed/elf.hpp"
#include "cellseed/prx_import.hpp"
#include "cellseed/gcm_probe.hpp"
#include <optional>
#include <memory>
#include <vector>
#include "cellseed/ram_output.hpp"
#include "cellseed/rsx_point_renderer.hpp"
#include "cellseed/rsx_indexed_renderer.hpp"

namespace cellseed {
// CELL_LV2 initial r3/r4/r5/r6, above the 112-byte initial frame. Inputs
// are guest-provided values only; do not forward host argv paths or environ.
[[nodiscard]] bool install_entry_arguments(Ppu& cpu,Memory& mem,
    std::span<const std::string_view> args,std::span<const std::string_view> env);
// A process-local, opaque guest resource. The name is eight binary bytes in guest order.
struct LwMutexQueue { std::uint32_t control, id, attribute; std::uint64_t name_be; };
struct LwCondQueue { std::uint32_t control, id, mutex_control, mutex_id; std::uint64_t name_be; };
struct TtyByte { std::uint8_t channel, value; };
struct GcmFirstSegment {
    std::uint32_t io,io_bytes,command_bytes,local_bytes,context,callback,offset_table;
    static constexpr std::uint32_t first_begin=0x1000,first_end=0x7ffc;
    static constexpr std::uint32_t segment_bytes=0x8000,modern_local_bytes=0x0f900000;
};
// Explicit opt-in metadata for cellGcmSetDebugOutputLevel. Named level0
// is wire value 1 (not 0); no actual host debug logging/rendering asserted.
struct GcmDebugOutputState {
    std::uint8_t wire_level=1;
    std::uint64_t requests=0;
};
// An admitted unbound tile descriptor. No tiling/compression or host access.
struct GcmTileDescriptor {
    std::uint8_t location,comp,bank;
    std::uint16_t base;
    std::uint32_t offset,size,pitch;
    bool operator==(const GcmTileDescriptor&) const = default;
};
struct GcmTileInfoState {
    std::array<std::optional<GcmTileDescriptor>,15> slots{};
    std::array<bool,15> bound{};
    std::uint64_t requests=0,bind_requests=0;
    bool operator==(const GcmTileInfoState&) const = default;
};
// Guest function descriptor snapshot, never a host function or invocation.
struct GcmFlipHandlerRegistration {
    std::uint32_t descriptor,entry,toc;
    bool operator==(const GcmFlipHandlerRegistration&) const = default;
};
struct GcmFlipHandlerState {
    std::optional<GcmFlipHandlerRegistration> handler;
    std::uint64_t initial_toc=0,registrations=0,unregistrations=0;
    bool operator==(const GcmFlipHandlerState&) const = default;
};
// Graphics exception callback registration is independent from flip
// delivery. Only the guest descriptor snapshot is retained in this model.
struct GcmGraphicsHandlerRegistration {
    std::uint32_t descriptor,entry,toc;
    bool operator==(const GcmGraphicsHandlerRegistration&) const = default;
};
struct GcmGraphicsHandlerState {
    std::optional<GcmGraphicsHandlerRegistration> handler;
    std::uint64_t registrations=0,unregistrations=0;
    bool operator==(const GcmGraphicsHandlerState&) const = default;
};

// A process-local opaque memory handle with one physical backing.
// No guest virtual address until a separate mapping model is admitted.
struct MmapperMemoryObject {
    std::uint32_t id=0,size=0,alignment=0;
    std::uint64_t flags=0;
};

// A single explicit virtual-only 256 MiB reservation. No physical
// allocation, mapping, access rights, or guest pointer exposure beyond the
// returned address; the entire interval remains inaccessible.
struct MmapperAddressReservation {
    std::uint32_t base=0,size=0;
    std::uint64_t flags=0;
};

// Capture-only semantics for one pinned public static1 first publication.
// The caller supplies independent expected source bytes (not bundled ELF).
// Validated never means executable: compression/tiling metadata gate remains.
struct Static1CaptureSource {
    std::array<std::uint32_t,24> vp_words{};
    std::array<std::uint8_t,48> fp_bytes{};
    std::array<std::uint8_t,144> vertex_bytes{};
};
enum class Static1CaptureFailure : std::uint8_t { unattempted, none, boundary, metadata, packet, payload, source };
struct Static1LiveFifoObservation {
    Static1CaptureFailure failure=Static1CaptureFailure::unattempted;
    std::uint32_t reject_io=0,reject_method=0,reject_value=0;
    std::uint32_t guest_put=0,guest_get=0,guest_ref=0;
    std::uint32_t packets=0,draw_scopes=0,draw_mode=0,draw_first=0,draw_count=0;
    std::uint32_t color_offset=0,depth_offset=0,fp_offset=0,vertex_offset=0;
    std::uint32_t begin_io=0,end_io=0,attempted_reference=0;
    std::array<std::uint32_t,159> fifo{};
    Static1CaptureSource source;
    bool validated() const noexcept {return failure==Static1CaptureFailure::none;}
};
// Separate opt-in state-only consumer for the first static1 metadata
// prefix. No renderer state is installed and no attachment is written.
struct Static1MetadataRegister {
    std::uint32_t method=0,value=0,writes=0;
};
struct Static1MetadataPrefixState {
    std::array<Static1MetadataRegister,42> registers{};
    std::uint32_t unique=0,packets=0,writes=0,commits=0;
    std::uint32_t input_get=0,output_get=0,published_put=0,guest_ref=0;
    std::uint32_t blocker_io=0,blocker_method=0,blocker_value=0;
    [[nodiscard]] std::optional<std::uint32_t> value(std::uint32_t method) const noexcept {
        for(std::uint32_t i=0;i<unique;++i)if(registers[i].method==method)return registers[i].value;
        return {};
    }
};

// A deliberately virtual display configuration, not host monitor state or
// evidence of a rendered frame. The profile admits only primary output 0.
struct VirtualVideoState {
    std::uint8_t resolution=2,scan=1,conversion=0,aspect=2,format=0;
    std::uint16_t refresh=1; // 59.94 Hz declaration; no actual clock
    std::uint32_t pitch=1280*4;
    std::uint64_t state_queries=0,configurations=0,config_queries=0,availability_queries=0;
};
struct DisplayBufferDescriptor {
    std::uint32_t offset,pitch,width,height;
    bool operator==(const DisplayBufferDescriptor&) const = default;
};
struct DisplaySetupState {
    std::optional<std::uint32_t> requested_flip_mode;
    std::array<std::optional<DisplayBufferDescriptor>,8> buffers{};
    std::uint64_t mode_requests=0,buffer_updates=0;
};
struct SysutilCallbackRegistration {
    std::uint32_t descriptor,userdata;
};
struct SysutilRegistry {
    std::array<std::optional<SysutilCallbackRegistration>,4> slots{};
    std::uint64_t registrations=0,unregistrations=0;
};
struct SysutilCommand {
    std::uint64_t status,param;
    bool operator==(const SysutilCommand&) const = default;
};
struct SysutilPendingQueue {
    static constexpr std::size_t capacity=16;
    std::array<SysutilCommand,capacity> commands{};
    std::size_t pending=0;
    std::uint64_t empty_polls=0,blocked_polls=0;
    [[nodiscard]] std::span<const SysutilCommand> queued() const noexcept {
        return {commands.data(),pending};
    }
};
// Explicit host-scheduled logical event, not physical scanout or vblank.
struct RsxXrgbCompletionEvent {
    std::uint32_t context_id,buffer_id,flip_io,guest_put;
    std::uint64_t due;
    bool logical_timing_only=true,raw_x_uncalibrated=true;
};
struct RsxXrgbLogicalTimestampReads {
    std::array<std::uint64_t,2> counts{};
    bool logical_timing_only=true;
};
struct RsxXrgbCompletionModel {
    std::optional<RsxXrgbCompletionEvent> pending,completed;
};
struct RsxXrgbPollSleep {
    std::optional<std::uint64_t> pending_pc;
    std::uint64_t deadline=0;
    std::array<std::uint32_t,4> reserved_slot{};
    unsigned requested=0,completed=0;
};
struct FlipWaitingState {
    bool status_known=false; // no inferred initial completed status
    bool done=false;
    std::uint64_t completed_queries=0;
    std::uint64_t resets=0,waiting_queries=0;
};
// Explicit host-only bounded headless scanout. Queueing a flip does not
// complete it. The host must actually latch packed guest-local pixels.
struct HeadlessFlipBuffer {
    std::uint32_t id;
    DisplayBufferDescriptor descriptor;
};
struct HeadlessFlipState {
    std::optional<HeadlessFlipBuffer> pending,front;
    std::array<std::uint8_t,64*64*4> front_pixels{};
    std::uint64_t submitted=0,completed=0;
};
// Separate host-only incremental puller. The exact-only profile has at
// most ten verified host-reference draws (not physical PS3 fidelity).
// Experimental scopes require an explicit host policy, never guest state.
enum class RsxPrefixMode : std::uint8_t { exact_only, experimental_ideal_smooth };
enum class RsxDrawQuality : std::uint8_t { uncommitted, verified_host_reference, uncalibrated_ideal_smooth };
enum class RsxExperimentalModel : std::uint8_t { none, ideal_area_integral_smooth_polygon_v1 };
struct RsxExperimentalPolygonCallbacks {
    RsxPointRenderer smooth=nullptr,points=nullptr,line=nullptr,stipple=nullptr;
};
struct RsxDrawPrefixState {
    std::uint32_t committed=0,verified_prefix_draws=0,uncalibrated_draw_mask=0;
    std::uint32_t display_buffer_index=0;
    std::array<std::uint32_t,14> begin{},end{},mode{};
    std::array<RsxDrawQuality,14> scope_quality{};
    RsxPrefixMode reference_mode=RsxPrefixMode::exact_only;
    RsxDrawQuality surface_quality=RsxDrawQuality::uncommitted;
    RsxExperimentalModel experimental_model=RsxExperimentalModel::none;
    std::optional<std::uint32_t> first_uncalibrated_ordinal,first_uncalibrated_begin_io;
    bool operator==(const RsxDrawPrefixState&) const = default;
};
// Separate experimental one-shot original-sized headless scanout. Queue
// does not latch. Snapshot quality is copied from the committed surface.
struct RsxExperimentalHeadlessFrame {
    HeadlessFlipBuffer selected;
    RsxDrawPrefixState quality;
    std::uint32_t guest_put,guest_get,guest_ref,queue_io;
};
struct RsxExperimentalHeadlessFlipState {
    static constexpr std::uint32_t width=1280,height=720,bytes=width*height*4;
    std::optional<RsxExperimentalHeadlessFrame> pending,front;
    std::vector<std::uint8_t> reserved_pixels,front_pixels,second_pixels;
    bool two_frames=false;
    std::uint64_t label_releases=0,label_acquires=0;
    std::optional<RsxDrawPrefixState> first_surface_quality;
    std::uint64_t submitted=0,completed=0;
    std::uint64_t virtual_sleep_requests=0,virtual_sleep_completions=0;
};
struct FlipAppendState {
    std::uint64_t commands=0;
    std::uint32_t last_ea=0,last_id=0;
};
// Exact explicitly written NV4097 state words, without a renderer or
// guessed initial defaults. Each optional word is absent until committed.
struct RsxRasterState {
    std::optional<std::uint32_t> color_mask,mrt_mask,viewport_horizontal,viewport_vertical,clip_min,clip_max,
        clear_color,depth_test,depth_func,shade_model,front_face,z_min_max_control;
    std::array<std::optional<std::uint32_t>,8> viewport_transform{};
    std::array<std::optional<std::array<std::uint32_t,2>>,8> viewport_clips{};
    // Logical ordered invalidation events only. No texture cache contents or
    // actual sampling exist in this metadata-only gate.
    std::uint64_t fragment_texture_invalidation_generation=0,vertex_texture_invalidation_generation=0;
    std::uint64_t packets=0,writes=0;
};
struct RsxTransformState {
    static constexpr std::size_t slots=544;
    using Instruction=std::array<std::uint32_t,4>;
    std::optional<std::uint32_t> load,start;
    std::array<std::optional<Instruction>,slots> program{};
    std::uint64_t packets=0,writes=0,uploaded_instructions=0;
};
struct RsxShaderParameters {
    static constexpr std::size_t slots=468;
    using Constant=std::array<std::uint32_t,4>;
    std::optional<std::uint32_t> input_mask,output_mask,requested_timeout,constant_load;
    std::array<std::optional<Constant>,slots> constants{};
    std::uint64_t packets=0,writes=0,uploaded_constants=0;
};
struct RsxVertexArrayBinding {
    std::optional<std::uint32_t> format,offset;
    std::uint32_t element_bytes=0,stride=0,alignment=0,capacity=0;
};
struct RsxVertexArrays {
    std::array<RsxVertexArrayBinding,16> attributes{};
    std::uint64_t packets=0,writes=0;
};
// Explicit local, normalized linear single-level color texture descriptor
// metadata. No reads of texture contents or sampling are performed.
struct RsxTextureDescriptorMetadata {
    std::optional<std::uint32_t> offset,format,remap,size0,size1,control,filter,wrap;
    std::uint32_t width=0,height=0,pitch=0,read_span=0;
    bool complete=false;
};
struct RsxTextureMetadataState {
    std::array<RsxTextureDescriptorMetadata,16> slots{};
    std::uint64_t packets=0,writes=0;
};
// Raw local literal-only InlineTransfer plans. Destination is in owned
// RSX local memory, never a host or arbitrary main-memory pointer.
struct RsxInlineLiteralWrite {
    std::uint32_t program_offset=0,program_bytes=0,destination=0,word_count=0;
    std::array<std::uint32_t,4> data{};
};
struct RsxInlineLiteralModel {
    static constexpr std::size_t max_transfers=32,max_program_slots=128;
    std::uint64_t committed_transfers=0,committed_words=0;
};
// Explicit no-draw metadata profile: local BE16 index descriptor and
// bounded lookahead witness. Never executes BEGIN/END or marks a draw done.
// Dedicated opt-in reference initialization/ideal-RNE metadata. This is
// independent of physical reset and spatial dither calibration.
enum class RsxToggleOrigin : std::uint8_t {unknown,reference_init,guest_packet};
struct RsxReferenceInit {
    // Public RPCS3 rsx_state::init implementation, not a physical dump.
    static constexpr char reference_revision[]="127867be7ace3eb40b2bdc0ac0b2e75bfedce18b";
    static constexpr std::array<std::uint32_t,8> methods{0x183cu,0x310u,0x304u,0x374u,0x348u,0x328u,0x300u,0x36cu};
    std::uint32_t context_id=0;
    std::array<std::uint32_t,8> raw{};
    std::array<RsxToggleOrigin,8> origin{};
    bool uncalibrated_reference_init=false,uncalibrated_dither_quantization=false;
    // Called only for a freshly committed first-segment GCM initialization.
    static RsxReferenceInit fresh(std::uint32_t id) noexcept {
        RsxReferenceInit r{};r.context_id=id;r.raw[6]=1;r.origin.fill(RsxToggleOrigin::reference_init);return r;
    }
    bool write(std::size_t n,std::uint32_t value) noexcept {
        if(n>=raw.size() || value>1u || (n==7u && value))return false;
        raw[n]=value;origin[n]=RsxToggleOrigin::guest_packet;return true;
    }
    // A caller stages this on a private copy and commits only after the
    // complete batch and every renderer callback have succeeded.
    bool stage_draw(std::uint32_t id,bool font) noexcept {
        if(!context_id || context_id!=id)return false;
        bool assumed=false;
        for(std::size_t n=0;n<raw.size();++n){
            if(origin[n]==RsxToggleOrigin::unknown || (n==6u ? raw[n]>1u : raw[n]!=(font && n==1u?1u:0u)))return false;
            assumed|=origin[n]==RsxToggleOrigin::reference_init;
        }
        if(font && (origin[1]!=RsxToggleOrigin::guest_packet || origin[3]!=RsxToggleOrigin::guest_packet))return false;
        uncalibrated_reference_init|=assumed;uncalibrated_dither_quantization|=raw[6]!=0u;
        return true;
    }
    bool operator==(const RsxReferenceInit&) const noexcept=default;
};
struct RsxIndexedMetadata {
    static constexpr std::uint32_t max_indices=16384;
    std::optional<std::uint32_t> clip_planes,index_offset,index_dma;
    std::array<std::optional<std::uint32_t>,6> disable_toggles{}; // cull, blend, alpha, logic, front/back stencil
    std::optional<RsxReferenceInit> reference_init{};
    std::uint64_t cache_generation=0,packets=0,writes=0;
    std::uint32_t candidate_count=0,candidate_min=0,candidate_max=0,candidate_ranges=0,attribute_mask=0;
};
// Strict opt-in metadata only for the final rectilinear font scope.
struct RsxFontMetadata {
    std::optional<std::uint32_t> blend_src,blend_dst,blend_equation,blend,logic,depth;
    std::uint32_t quads=0,vertices=0;
    std::uint32_t validated_stage=0; // 1 state, 2 program/atlas, 3 VP, 4 attributes
};
struct RsxFragmentBinding {
    std::optional<std::uint32_t> address,local_offset,control;
    std::uint64_t packets=0,writes=0;
    // Explicit 64-byte local metadata profile; not a shader execution result.
    std::uint32_t program_bytes=0,required_temporaries=0,declared_temporaries=0;
    std::uint32_t required_texcoords=0;
    std::array<std::optional<std::uint32_t>,8> texcoord_controls{};
    bool metadata_complete=false;
};
struct RsxSurfaceState {
    // color A/B/C/D and Z; raw DMA handles, pitches and offsets.
    std::array<std::optional<std::uint32_t>,5> dma{},pitch{},offset{};
    std::optional<std::uint32_t> format,target,clip_h,clip_v,window_offset,shader_window;
    std::uint32_t width=0,height=0,color_span=0,depth_span=0;
    bool complete=false;
    // XRGB descriptor admission is metadata-only unless a separately
    // opted-in preserve-X clear policy is installed; no draw or present.
    bool metadata_only_xrgb=false;
    std::uint64_t packets=0,writes=0;
};
// Explicit no-draw storage policy for validated XRGB descriptor backing.
// High X bytes are retained, never interpreted as alpha or calibrated.
struct RsxGenericXrgbClearModel {
    std::uint64_t committed_clears=0,committed_rgb_pixels=0,committed_depth_pixels=0;
    bool raw_x_uncalibrated=false;
};
struct RsxClearState {
    // Explicit, reference reset values for this scoped profile only.
    std::uint32_t zstencil=0xffffff00u,scissor_h=0x10000000u,scissor_v=0x10000000u,stencil_mask=0xffu,depth_mask=1u;
    std::uint64_t packets=0,writes=0,clears=0,color_pixels=0,depth_pixels=0;
};
// Host diagnostic only. A complete XRGB color clear is still refused:
// the raw storage rule for X is uncalibrated. These are command-derived
// semantic masks, not observed PS3 pixels or a committed operation.
struct RsxXrgbClearWitness {
    std::uint32_t io,format,command,x,y,width,height;
    std::uint32_t color_offset,depth_offset,color_pitch,depth_pitch;
    std::uint32_t rgb_mask,rgb,zmask,zstencil;
    bool x_storage_unknown=true;
};
// Explicit no-draw first-pair model. Ticks are logical committed report/
// clear event ordinals, not nanoseconds, wall clock or PS3 GPU timing.
// Owned experimental storage policy: only the RGB and Z/S values are
// semantic. The preserved X bytes are a deterministic model, not calibrated
// physical RSX memory. The committed witness/taint is sticky for this process.
struct RsxXrgbPreserveStorageModel {
    std::optional<RsxXrgbClearWitness> committed_clear;
    std::uint64_t committed_rgb_pixels=0;
    bool raw_x_uncalibrated=false;
};
// Explicit host-owned label slot for one ordered no-draw backend-release
// transaction. The release is a synchronous model effect, not hardware
// latency, flip completion or an interrupt.
struct RsxBackendLabelRelease {
    std::uint32_t index,encoded,before,value;
};
// Opt-in synchronous *indexed/font* completion witness. The owned
// label is released only after the actual complete draw publication;
// this is not physical pipeline latency, a flip, or a cache simulation.
struct RsxIndexedBackendLabelWitness {
    std::uint32_t context_id,input_get,tail_io,output_get;
    std::uint32_t invalidations;
    RsxBackendLabelRelease release;
};
struct RsxIndexedBackendLabelModel {
    std::uint32_t owned_index;
    std::optional<RsxIndexedBackendLabelWitness> committed;
};
// Dedicated one-shot queued submission of a previously committed
// indexed/font ideal-model attachment. This is not a displayed image,
// completion token, timing event or host readback.
struct RsxIndexedPendingFlip {
    std::uint32_t context_id,input_get,flip_io,guest_put,guest_get,guest_ref;
    HeadlessFlipBuffer selected;
    std::uint32_t backend_index,backend_value;
    bool uncalibrated_render=true,uncalibrated_reference_init=true,uncalibrated_dither_quantization=true;
};
// Explicit host-injected logical completion and separate diagnostic acquire
// prefix. No predicted due time, submission to a host display or IRQ.
struct RsxIndexedFlipCompletion {
    RsxIndexedPendingFlip submission;
    std::uint32_t wait_ea;
    std::array<std::uint32_t,4> previous_slot;
    bool logical_only=true;
};
struct RsxIndexedWaitAcquireWitness {
    std::uint32_t context_id,input_get,output_get,guest_put,guest_ref,buffer_id;
};
struct RsxIndexedFlipCompletionModel {
    std::optional<RsxIndexedFlipCompletion> completed;
    std::optional<RsxIndexedWaitAcquireWitness> acquired;
};
struct RsxXrgbBackendLabelModel {
    std::uint32_t owned_index;
    std::optional<RsxBackendLabelRelease> committed_release;
};
// Separate one-shot initial empty-pipeline transaction. Values describe
// ordered logical label effects only, not hardware completion latency.
struct RsxIdleBarrierWitness {
    std::uint32_t index,before,first_release,acquire,final_release,guest_get,guest_put,guest_ref;
};
struct RsxIdleBarrierModel {
    std::uint32_t owned_index;
    std::optional<RsxIdleBarrierWitness> committed;
};
// Host-only readback of a single accepted XRGB clear-and-flip command
// batch. Neither a capture nor a pending request sets guest flip DONE.
// Report numbers are logical model ordinals and raw X is uncalibrated.
struct RsxXrgbReadbackFrame {
    HeadlessFlipBuffer selected;
    std::uint32_t flip_io,guest_put,guest_get,guest_ref;
    std::uint32_t backend_index,backend_value;
    std::uint64_t begin_tick,end_tick;
    bool raw_x_uncalibrated=true,logical_timing_only=true;
};
struct RsxXrgbHeadlessReadback {
    static constexpr std::uint32_t max_width=1280,max_height=720;
    static constexpr std::size_t max_rgb_bytes=static_cast<std::size_t>(max_width)*max_height*3;
    std::optional<RsxXrgbReadbackFrame> pending,captured;
    std::vector<std::uint8_t> reserved_pixels,rgb_pixels;
};
struct RsxLocalReportModel {
    std::optional<std::uint32_t> context_id;
    std::array<std::optional<std::uint64_t>,2> ticks{};
    std::uint64_t committed_events=0;
    std::uint32_t committed_depth_clears=0;
};
// Explicitly bounded two-frame extension; keep the first capture and its
// committed model witnesses intact even when the second publication fails.
struct RsxXrgbPriorFrame {
    RsxLocalReportModel reports;
    RsxXrgbPreserveStorageModel storage;
    RsxBackendLabelRelease label;
};
struct RsxXrgbSequentialFrames {
    RsxXrgbHeadlessReadback second;
    std::optional<RsxXrgbPriorFrame> first_history;
};
// Explicit finite repeatable lifecycle. Every image has independent
// preallocated storage and completed epoch witnesses are immutable.
struct RsxXrgbEpochHistory {
    RsxXrgbPriorFrame prior;
    RsxXrgbCompletionEvent completion;
    RsxXrgbPollSleep sleep;
    RsxXrgbLogicalTimestampReads timestamp_reads;
    std::uint32_t wait_ea;
};
struct RsxXrgbRepeatableFrames {
    static constexpr unsigned max_frames=4;
    unsigned limit=0;
    std::array<RsxXrgbHeadlessReadback,max_frames-1> additional{};
    std::array<std::optional<RsxXrgbEpochHistory>,max_frames-1> completed_epochs{};
};
struct RsxPrimitiveState {
    std::optional<std::uint32_t> point_size,line_width,line_smooth,line_stipple,line_stipple_pattern,
        polygon_smooth,polygon_stipple,front_polygon_mode,back_polygon_mode;
    std::optional<std::array<std::uint32_t,32>> polygon_stipple_pattern;
    std::uint64_t packets=0,writes=0,invalidations=0;
};
struct RsxPointBridgeStats {
    std::uint64_t renderer_calls=0,committed_draws=0;
    bool renderer_missing=false,renderer_refused=false,padding_refused=false;
};
struct RsxStateReject {
    std::uint32_t io,header,method,value,staged_packets,staged_writes;
    std::uint32_t staged_transform_packets=0,staged_transform_writes=0;
    std::uint32_t staged_parameter_packets=0,staged_parameter_writes=0;
    std::uint32_t staged_vertex_packets=0,staged_vertex_writes=0;
    std::uint32_t staged_fragment_packets=0,staged_fragment_writes=0;
    std::uint32_t staged_surface_packets=0,staged_surface_writes=0;
    bool staged_surface_complete=false;
    std::uint32_t staged_clear_packets=0,staged_clear_operations=0;
    std::uint64_t staged_color_pixels=0,staged_depth_pixels=0;
    std::uint32_t staged_primitive_packets=0,staged_primitive_writes=0,staged_invalidations=0;
    std::uint64_t staged_fragment_texture_generation=0,staged_vertex_texture_generation=0;
    std::uint32_t staged_texture_packets=0,staged_texture_writes=0,staged_complete_textures=0;
    std::uint64_t staged_generic_xrgb_clears=0,staged_generic_xrgb_rgb_pixels=0,staged_generic_xrgb_depth_pixels=0;
    bool staged_generic_xrgb_uncalibrated=false;
    std::optional<std::uint32_t> staged_z_min_max_control{};
    std::uint32_t staged_viewport_clip_count=0;
    std::uint64_t staged_uploaded_vp_instructions=0,staged_uploaded_constant_vectors=0;
    std::uint32_t staged_inline_literal_transfers=0,staged_inline_literal_words=0;
    std::array<RsxInlineLiteralWrite,RsxInlineLiteralModel::max_transfers> staged_inline_literals{};
    std::optional<RsxFragmentBinding> staged_fragment_metadata{};
    std::optional<RsxIndexedMetadata> staged_indexed_metadata{};
    std::optional<RsxFontMetadata> staged_font_metadata{};
};
struct RsxMappedFifoStats {
    std::uint64_t maps=0,unmaps=0,resets=0,publishes=0,nops=0,set_refs=0;
};
// Type-specific, process-private event flags. No waiter, thread, IPC or IRQ state.
struct EventFlagState {
    std::uint32_t id,protocol,type;
    std::uint64_t name_be,pattern;
};
struct EventFlagStats {
    std::uint64_t creates=0,destroys=0,gets=0,sets=0,clears=0,reaped=0;
    std::uint64_t waits=0,trywaits=0,trywait_busy=0,timed_waits=0,timeouts=0,cancels=0;
};
struct SemaphoreState {std::uint32_t id,protocol;std::int32_t value,maximum;std::uint64_t name_be;};
struct PpuSemaphoreStats {std::uint64_t creates=0,destroys=0,gets=0,acquired=0,try_busy=0,posts=0,enqueued=0,woken=0,timeouts=0,deadlocks=0,reaped=0,peak_waiters=0,post_busy=0,last_busy_caller=0,last_busy_amount=0;};
// Read-only bounded scheduler observation; never creates or wakes a waiter.
struct PpuSemaphoreWaitProbe {
    std::uint64_t thread_id,semaphore_id,timeout,sequence;
    std::optional<std::uint64_t> deadline;
    bool operator==(const PpuSemaphoreWaitProbe&) const = default;
};
struct PpuMutexMultiStats {
    std::uint64_t peak_waiters=0,partial_transfers=0,last_owner=0,last_woken=0,last_remaining=0;
};
struct PpuPairMutexStats {
    std::uint64_t creates=0,locks=0,unlocks=0,destroys=0,enqueued=0,transfers=0,timeouts=0,deadlocks=0,owner_errors=0,reaped=0;
};
struct PpuPairFlagStats {
    std::uint64_t enqueued=0,set_woken=0,cancel_woken=0,timeouts=0,deadlocks=0;
};
struct PpuSleepStats {
    std::uint64_t enqueued=0,completed=0,immediate=0,last_caller=0,last_seconds=0,last_deadline=0;
};
struct PpuSequentialJoinStats {std::uint64_t creates=0,joined=0,retired=0,id=0,exit_value=0;};
struct PpuJoinableWaveStats {
    std::uint64_t creates=0,joined=0,retired=0,id=0,slot=0,exit_value=0;
};
struct PpuDetachedReuseStats {
    std::uint64_t creates=0,reaped=0,retired=0,last_id=0,last_reaped_id=0,last_slot=0,last_reaped_slot=0;
};
struct PpuZombieStats {
    std::uint64_t master_exits=0,orphan_joins=0,process_reaps=0;
};
struct PpuThreadExitStats {
    std::uint64_t attempts=0,completed=0,last_caller=0,last_value=0,last_tp=0;
};
struct PpuCreateProbe {
    std::uint64_t caller,id_out,descriptor,argument,priority,stack_bytes,flags,name;
};
struct PpuThreadPairStats {
    std::uint64_t main_retired=0,worker_retired=0,creates=0,joins=0,blocked_joins=0,exits=0,identities=0,nested_retired=0,sibling_retired=0,third_sibling_retired=0,fourth_sibling_retired=0,fifth_sibling_retired=0,detached_second_retired=0,detached_third_retired=0,detached_fourth_retired=0,wave_tail_retired=0,last_context=0;
};
// Explicit empty-process reference resource limit configuration. This records
// the admitted request only; it creates no SPU local store/object/thread,
// scheduler, mailbox, interrupt, task or workload.
struct Lv2SpursAttributeReference {
    static constexpr std::uint32_t bytes=512,alignment=8;
    std::uint64_t address=0;
    std::uint32_t revision=0,sdk_version=0,n_spus=0,spu_priority=0,ppu_priority=0;
    bool exit_if_no_work=false;
    std::optional<std::uint32_t> prefix_size{};
    std::array<std::uint8_t,15> prefix{};
};
struct Lv2SpuResourceLimits {
    std::uint32_t requested_total,raw_limit,managed_limit;
};
// Copy/fill refer to the immutable ELF backing by offset; INFO is not LS data.
struct Lv2SpuImageSegment {std::uint32_t type,ls,size,offset;};
struct Lv2SpuImageReference {
    std::uint32_t id,descriptor,entry,elf_bytes,segment_count;
    std::array<Lv2SpuImageSegment,32> segments{};
};
struct Lv2SpuGroupReference {
    std::uint32_t id,count,priority,name_size,context_bytes,initialized_threads=0;
    std::array<std::uint8_t,128> name{};
    bool started=false;
    std::uint32_t exited_threads=0;
    bool completed=false;
    bool joined=false;
    std::uint32_t group_exit_status=0; // actual group status, distinct from each member status
    std::uint32_t closed_image_id=0; // historical association, never a live image handle
    std::uint32_t exception_queue_id=0; // distinct group event, never a thread USER port
};
struct Lv2OwnedEventQueueReference {
    using Event=std::array<std::uint64_t,4>;
    std::uint32_t id,protocol,type,capacity;
    std::uint64_t key;
    std::array<std::uint8_t,8> name{};
    std::vector<Event> storage;
    std::uint32_t pending=0,waiters=0,ports=0;
    std::uint32_t group_exception_refs=0;
    std::uint32_t local_port_refs=0; // local PPU ports, separate from SPU event links
};
struct Lv2OwnedLocalEventPort {
    std::uint32_t id,queue_id=0;
    std::uint64_t name=0;
};
struct Lv2DormantSpuThreadReference {
    std::uint32_t id,group_id,slot,image_id,entry,name_size,option;
    std::array<std::uint8_t,128> name{};
    std::array<std::uint64_t,4> arguments{};
    // Real, independently staged immutable local-store bytes. No start,
    // loader trampoline, register/PC activation, MFC or scheduler yet.
    std::unique_ptr<const Spu> context;
    std::uint32_t signal_config=0; // two signal-notification OR/overwrite bits
    // Owned PPU event queue ID per user event port; zero means disconnected.
    std::array<std::uint32_t,64> user_event_connections{};
    std::optional<std::uint32_t> mapped_id_output{}; // protected in explicit mapped PUT profile
};
struct Lv2RunningSpuReference {
    std::unique_ptr<Spu> context;
    std::uint64_t retired=0;
    std::optional<Result> stop;
    std::unique_ptr<MfcChannels> signal_channels;
    std::optional<Result> signal_wait;
    std::uint64_t signal_writes=0,signal_reads=0;
    std::optional<Result> mailbox_wait;
    std::optional<Result> decrementer_wait;
    std::uint64_t user_events_admitted=0;
    std::optional<std::uint32_t> thread_exit_status; // actual STOP0x102 outbound status
};
struct Lv2Result {
    Result cpu; // retired is per invocation, not the process lifetime
    std::uint64_t syscall = 0; // original r11 for exit or unhandled syscall
    std::int32_t exit_status = 0; // valid only for Stop::guest_exit
};

// Opt-in, single-process HLE for synthetic plaintext ELF development.
// Use a new instance for a new process. No syscall reaches the host OS.
class Lv2Process {
public:
    static constexpr std::size_t lwmutex_limit=64;
    static constexpr std::size_t event_flag_limit=32;
    static constexpr std::uint64_t event_timeout_limit_us=1'000'000'000;
    static constexpr std::uint32_t main_thread_id=1; // matches CellTls::thread in the integrated profile
    struct DisconnectedPadIo {
        static constexpr std::size_t old_info_bytes=648;
        std::uint32_t max_connect=0;
        // Seven physical controller ports, distinct from the 127-entry old
        // pad-info ABI. No host-device association or pending connect events.
        std::array<std::uint32_t,7> port_settings{};
        std::array<bool,7> connected{};
    };
    static constexpr std::size_t tty_capture_limit=16*1024;
    static constexpr std::size_t tty_large_capture_limit=16*1024*1024;
private:
    // Only the prefix of this bounded buffer exposed by tty() is committed.
    std::array<TtyByte,tty_capture_limit> tty_capture_{};
    // Opt-in allocation before the first guest instruction. Preserve legacy
    // inline storage and never allocate/resize while processing syscall 403.
    std::unique_ptr<TtyByte[]> tty_large_capture_;
    std::size_t tty_size_=0;
    std::array<LwMutexQueue,lwmutex_limit> mutexes_{};
    std::size_t mutex_count_=0;
    std::uint32_t mutex_generation_=0; // monotonic guest token; never reuse on destroy
    // Explicit single-main condition lifecycle; not a scheduled multi-PPU queue.
    bool lwcond_reference_enabled_=false;
    std::array<LwCondQueue,64> lwconds_{};
    std::size_t lwcond_count_=0;
    std::uint32_t lwcond_generation_=0;
    struct PendingLwCondWait {std::uint32_t control,id,mutex_control,mutex_id,attribute,depth;std::uint64_t pc,timeout;};
    std::optional<PendingLwCondWait> pending_lwcond_wait_;
    [[nodiscard]] bool stable_lwcond_control(const Memory&,std::uint64_t,std::uint64_t) const noexcept;
    [[nodiscard]] bool validate_lwcond_mutex(const Memory&,const LwMutexQueue&) const noexcept;
    [[nodiscard]] Stop lwcond_reference_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] bool complete_lwcond_wait(Ppu&,Memory&) noexcept;
    bool event_flags_enabled_=false,event_flag_immediate_=false,event_flag_timed_=false,event_flag_cancel_=false;
    struct PendingFlagWait {std::uint64_t id,pattern,out,pc;};
    std::optional<PendingFlagWait> pending_flag_wait_;
    std::array<EventFlagState,event_flag_limit> event_flags_{};
    std::size_t event_flag_count_=0;
    std::uint32_t event_flag_generation_=0;
    EventFlagStats event_flag_stats_{};
    [[nodiscard]] Stop event_flag_syscall(std::uint64_t,Ppu&,Memory&) noexcept;
    void close_event_flags() noexcept;
    // Identify the sole admitted CPU context; not a guest pointer and never dereferenced.
    const Ppu* main_cpu_=nullptr;
    const Memory* main_memory_=nullptr; // sole admitted process address space
    bool main_priority_query_enabled_=false;
    bool owned_main_stack_page_query_enabled_=false;
    struct MainPriority {const Ppu* cpu;const Memory* memory;std::uint32_t value;};
    std::optional<MainPriority> main_priority_;
    bool tls_ro_lwmutex_attributes_enabled_=false,stdout_fstat_owned_stack_enabled_=false;
    bool mmapper_memory_object_enabled_=false,mmapper_search_map_enabled_=false,mapped_lwmutex_create_enabled_=false,mapped_lwmutex_lock_enabled_=false,tls_lwmutex_create_enabled_=false,tls_second_lwmutex_create_enabled_=false,tls_third_lwmutex_create_enabled_=false,mapped_lwmutex_recursive_lock_enabled_=false,mapped_lwmutex_recursive_unlock_enabled_=false,mapped_lwmutex_final_unlock_enabled_=false,tls_second_lwmutex_lock_enabled_=false,stdout_fstat_error_enabled_=false,tls_owned_lwmutex_operations_enabled_=false,mapped_tty_capture_enabled_=false,mapped_ramfs_append_enabled_=false;
    bool disconnected_pad_io_enabled_=false,disconnected_pad_info_enabled_=false;
    std::optional<DisconnectedPadIo> disconnected_pad_io_;
    [[nodiscard]] Stop disconnected_pad_init(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop disconnected_pad_info(Ppu&,Memory&) noexcept;
    std::uint64_t stdout_fstat_errors_=0;
    [[nodiscard]] Stop mmapper_search_map(Ppu&,Memory&) noexcept;
    bool mmapper_teardown_reference_enabled_=false,mmapper_teardown_started_=false;
    [[nodiscard]] Stop mmapper_unmap_memory(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop mmapper_free_memory(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop mmapper_free_address(Ppu&,Memory&) noexcept;
    std::optional<MmapperMemoryObject> mmapper_memory_object_;
    bool extended_mmapper_allocation_enabled_=false,second_mmapper_search_map_enabled_=false,second_mmapper_gcm_io_enabled_=false,gcm_label_address_enabled_=false;
    std::optional<MmapperMemoryObject> second_mmapper_object_;
    [[nodiscard]] Stop mmapper_allocate_memory(Ppu&,Memory&) noexcept;
    bool mmapper_address_reservation_enabled_=false;
    std::optional<MmapperAddressReservation> mmapper_address_reservation_;
    [[nodiscard]] Stop mmapper_reserve_address(Ppu&,Memory&) noexcept;
    bool sparse_spinlock_unlock_enabled_=false;
    std::uint32_t sparse_spinlock_unlocks_=0;
    [[nodiscard]] Stop sparse_spinlock_unlock(Ppu&,Memory&) noexcept;
    bool sparse_spinlock_lock_enabled_=false;
    struct SparseSpinlockRecord {std::uint64_t address=0;bool held=false;};
    std::array<SparseSpinlockRecord,64> sparse_spinlocks_{};
    std::size_t sparse_spinlock_count_=0;
    std::uint32_t sparse_spinlock_locks_=0;
    [[nodiscard]] Stop sparse_spinlock_lock(Ppu&,Memory&) noexcept;
    bool sparse_spinlock_init_=false;
    std::uint32_t sparse_spinlock_initializations_=0;
    [[nodiscard]] Stop sparse_spinlock_initialize(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop change_lwmutex(Ppu& p,Memory& m,PrxKind operation) noexcept;
    [[nodiscard]] Stop create_lwmutex(Ppu& p,Memory& m) noexcept;
    // Guest addresses (never native functions); two independent first-registration slots.
    std::array<std::uint32_t,2> exitspawn_descriptors_{};
    std::optional<GcmInitProbe> gcm_probe_;
    bool rsx_resources_=false,rsx_idle_context_=false,rsx_mapped_fifo_=false,gcm_first_segment_enabled_=false;
    std::optional<GcmFirstSegment> gcm_first_segment_;
    bool gcm_callback_blocked_=false;
    std::optional<VirtualVideoState> virtual_video_;
    bool virtual_video_availability_enabled_=false;
    std::optional<DisplaySetupState> display_setup_;
    std::optional<SysutilRegistry> sysutil_registry_;
    std::optional<SysutilPendingQueue> sysutil_pending_;
    std::optional<FlipWaitingState> flip_waiting_;
    std::optional<FlipAppendState> flip_append_;
    bool gcm_sdk_flip_enqueue_enabled_=false;
    bool spu_resource_limits_reference_enabled_=false,spurs_attribute_reference_enabled_=false,spurs_prefix_reference_enabled_=false;
    std::optional<Lv2SpursAttributeReference> spurs_attribute_reference_;
    [[nodiscard]] Stop initialize_spurs_attribute(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop set_spurs_attribute_prefix(Ppu&,Memory&) noexcept;
    std::optional<Lv2SpuResourceLimits> spu_resource_limits_;
    bool spu_image_reference_enabled_=false;
    std::optional<Lv2SpuImageReference> spu_image_reference_;
    std::uint32_t spu_image_next_id_=0x22000000u;
    [[nodiscard]] Stop import_spu_image(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop close_spu_image(Ppu&,Memory&) noexcept;
    bool spu_group_reference_enabled_=false;
    std::optional<Lv2SpuGroupReference> spu_group_reference_;
    std::uint32_t spu_group_next_id_=0x04000100u;
    [[nodiscard]] Stop create_spu_group(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop destroy_spu_group(Ppu&,Memory&) noexcept;
    bool spu_thread_reference_enabled_=false;
    bool spu_thread_mapped_output_reference_enabled_=false;
    bool spu_owned_mapped_dma_setup_reference_enabled_=false;
    bool spu_owned_mapped_dma_get_reference_enabled_=false;
    bool spu_owned_mapped_dma_tag_reference_enabled_=false;
    bool spu_owned_mapped_dma_second_get_reference_enabled_=false;
    bool spu_owned_mapped_dma_return_put_reference_enabled_=false;
    bool spu_owned_mapped_dma_response_put_reference_enabled_=false;
    bool spu_owned_mapped_dma_sync_putf_reference_enabled_=false;
    bool spu_sfx_reserved_input_experimental_enabled_=false;
    bool spu_sfx_reserved_input_experimental_used_=false;
    std::array<std::optional<Lv2DormantSpuThreadReference>,6> spu_thread_references_{};
    [[nodiscard]] Stop initialize_spu_thread(Ppu&,Memory&) noexcept;
    void close_spu_thread_references() noexcept;
    bool spu_signal_config_reference_enabled_=false;
    [[nodiscard]] Lv2DormantSpuThreadReference* find_owned_dormant_spu_thread(std::uint64_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop configure_spu_thread_signal(std::uint64_t,Ppu&,Memory&) noexcept;
    bool spu_user_event_connection_reference_enabled_=false;
    [[nodiscard]] Stop connect_spu_user_event(std::uint64_t,Ppu&,Memory&) noexcept;
    bool spu_common_event_port_reference_enabled_=false;
    [[nodiscard]] Stop connect_spu_common_event_port(std::uint64_t,Ppu&,Memory&) noexcept;
    bool spu_group_exception_queue_reference_enabled_=false;
    [[nodiscard]] Stop connect_spu_group_exception_queue(std::uint64_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] bool valid_spu_group_exception_connection() const noexcept;
    [[nodiscard]] bool valid_spu_user_event_connections() const noexcept;
    bool spu_group_start_reference_enabled_=false,spu_group_start_arguments_reference_enabled_=false;
    bool spu_group_decrementer_sync_reference_enabled_=false;
    std::array<std::optional<Lv2RunningSpuReference>,6> running_spu_references_{};
    std::size_t next_running_spu_=0;
    [[nodiscard]] Stop start_spu_group(Ppu&,Memory&) noexcept;
    [[nodiscard]] bool service_spu_group_execution() noexcept;
    bool spu_signal_wait_reference_enabled_=false;
    [[nodiscard]] Stop write_spu_thread_signal(Ppu&,Memory&) noexcept;
    bool spu_user_event_mailbox_reference_enabled_=false;
    [[nodiscard]] bool route_spu_user_event(std::size_t,Lv2RunningSpuReference&) noexcept;
    bool spu_thread_exit_reference_enabled_=false;
    [[nodiscard]] bool finish_spu_thread(std::size_t,Lv2RunningSpuReference&,const Result&) noexcept;
    bool owned_event_receive_reference_enabled_=false;
    [[nodiscard]] Stop receive_owned_event(Ppu&,Memory&) noexcept;
    bool owned_event_tryreceive_reference_enabled_=false;
    [[nodiscard]] Stop tryreceive_owned_events(Ppu&,Memory&) noexcept;
    bool spu_group_join_reference_enabled_=false;
    [[nodiscard]] Stop join_completed_spu_group(Ppu&,Memory&) noexcept;
    bool joined_spu_cleanup_reference_enabled_=false;
    bool joined_spu_image_close_reference_enabled_=false;
    bool joined_spu_mapping_teardown_reference_enabled_=false;
    [[nodiscard]] bool joined_spu_mapping_quiescent(const Memory&) const noexcept;
    [[nodiscard]] Lv2DormantSpuThreadReference* find_joined_spu_thread(std::uint64_t,Ppu&,Memory&) noexcept;
    bool owned_event_queue_reference_enabled_=false;
    static constexpr std::size_t owned_event_queue_limit_=4;
    std::array<std::optional<Lv2OwnedEventQueueReference>,owned_event_queue_limit_> owned_event_queues_{};
    // Disjoint from the existing isolated RSX context queue generation range.
    std::uint32_t owned_event_queue_next_id_=0x8d010000u;
    [[nodiscard]] Stop create_owned_event_queue(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop destroy_owned_event_queue(Ppu&,Memory&) noexcept;
    bool owned_event_queue_quiescent_cleanup_enabled_=false;
    [[nodiscard]] Stop drain_owned_event_queue(Ppu&,Memory&) noexcept;
    void close_owned_event_queues() noexcept;
    [[nodiscard]] bool has_owned_event_queue_id(std::uint64_t id) const noexcept;
    bool owned_local_event_port_reference_enabled_=false;
    std::array<std::optional<Lv2OwnedLocalEventPort>,8> owned_local_event_ports_{};
    std::uint32_t owned_local_event_port_next_id_=0x0e010000u;
    [[nodiscard]] bool valid_owned_local_event_ports() const noexcept;
    [[nodiscard]] Stop owned_local_event_port_syscall(std::uint64_t,Ppu&,Memory&) noexcept;
    bool gcm_xrgb_wait_flip_enqueue_enabled_=false;
    std::optional<std::uint32_t> gcm_xrgb_wait_flip_ea_;
    std::optional<RsxXrgbPollSleep> rsx_xrgb_poll_sleep_;
    std::optional<RsxXrgbCompletionModel> rsx_xrgb_completion_model_;
    std::optional<RsxXrgbLogicalTimestampReads> rsx_xrgb_logical_timestamp_reads_;
    std::optional<RsxXrgbSequentialFrames> rsx_xrgb_sequential_frames_;
    std::optional<RsxXrgbRepeatableFrames> rsx_xrgb_repeatable_frames_;
    std::optional<HeadlessFlipState> headless_flip_;
    std::optional<GcmDebugOutputState> gcm_debug_output_;
    bool gcm_tiled_pitch_enabled_=false;
    std::optional<GcmTileInfoState> gcm_tile_info_;
    bool gcm_bind_tile_enabled_=false,gcm_depth_tile_metadata_enabled_=false;
    std::optional<GcmFlipHandlerState> gcm_flip_handler_;
    std::optional<GcmGraphicsHandlerState> gcm_graphics_handler_;
    std::optional<Static1CaptureSource> static1_capture_expected_;
    std::optional<Static1LiveFifoObservation> static1_live_fifo_observation_;
    std::optional<Static1MetadataPrefixState> static1_metadata_prefix_;
    [[nodiscard]] bool stage_static1_metadata_prefix(Static1MetadataPrefixState&) const noexcept;
    void inspect_static1_live_fifo(const Memory&,std::uint32_t,std::uint32_t,std::uint32_t) noexcept;
    std::optional<RsxRasterState> rsx_raster_state_;
    std::optional<RsxTransformState> rsx_transform_state_;
    std::optional<RsxShaderParameters> rsx_shader_parameters_;
    std::optional<RsxVertexArrays> rsx_vertex_arrays_;
    std::optional<RsxFragmentBinding> rsx_fragment_binding_;
    std::optional<RsxInlineLiteralModel> rsx_inline_literal_model_;
    bool rsx_fragment_bind64_metadata_enabled_=false;
    std::optional<RsxIndexedMetadata> rsx_indexed_metadata_;
    RsxIndexedRenderer rsx_indexed_renderer_=nullptr;
    unsigned rsx_indexed_draw_limit_=1;
    bool rsx_reference_init_ideal_rne_enabled_=false;
    bool rsx_font_metadata_enabled_=false;
    RsxFontRenderer rsx_font_renderer_=nullptr;
    std::optional<RsxFontBridgeStats> rsx_font_bridge_stats_;
    std::optional<RsxIndexedBackendLabelModel> rsx_indexed_backend_label_model_;
    bool rsx_indexed_flip_submission_enabled_=false;
    std::optional<RsxIndexedPendingFlip> rsx_indexed_pending_flip_;
    bool gcm_indexed_wait_flip_enqueue_enabled_=false;
    std::optional<std::uint32_t> gcm_indexed_wait_flip_ea_;
    std::optional<RsxIndexedFlipCompletionModel> rsx_indexed_flip_completion_model_;
    bool rsx_indexed_wait_acquire_prefix_enabled_=false;
    bool rsx_indexed_second_draw_enabled_=false;
    std::optional<RsxIndexedBackendLabelWitness> rsx_indexed_second_draw_;
    bool gcm_indexed_second_flip_enqueue_enabled_=false;
    bool rsx_indexed_second_flip_submission_enabled_=false;
    bool gcm_indexed_second_wait_flip_enqueue_enabled_=false;
    std::optional<std::uint32_t> gcm_indexed_second_wait_flip_ea_;
    bool rsx_indexed_second_completion_enabled_=false;
    std::optional<RsxIndexedFlipCompletion> rsx_indexed_second_completion_;
    bool rsx_indexed_second_wait_acquire_prefix_enabled_=false;
    std::optional<RsxIndexedWaitAcquireWitness> rsx_indexed_second_acquire_;

    std::optional<RsxIndexedBridgeStats> rsx_indexed_bridge_stats_;
    std::optional<RsxTextureMetadataState> rsx_texture_metadata_;
    std::optional<RsxSurfaceState> rsx_surface_state_;
    std::optional<RsxClearState> rsx_clear_state_;
    std::optional<RsxGenericXrgbClearModel> rsx_generic_xrgb_clear_model_;
    bool rsx_xrgb_clear_probe_=false;
    std::optional<RsxXrgbClearWitness> rsx_xrgb_clear_witness_;
    std::optional<RsxLocalReportModel> rsx_local_report_model_;
    std::optional<RsxXrgbPreserveStorageModel> rsx_xrgb_preserve_storage_model_;
    std::optional<RsxXrgbBackendLabelModel> rsx_xrgb_backend_label_model_;
    std::optional<RsxIdleBarrierModel> rsx_idle_barrier_model_;
    bool rsx_shade_model_metadata_enabled_=false;
    bool rsx_front_face_metadata_enabled_=false;
    bool rsx_depth_control_metadata_enabled_=false;
    bool rsx_viewport_clip_metadata_enabled_=false;
    bool rsx_xrgb_descriptor_metadata_enabled_=false;
    bool rsx_texture_cache_metadata_enabled_=false;
    std::optional<RsxXrgbHeadlessReadback> rsx_xrgb_headless_readback_;
    std::optional<RsxPrimitiveState> rsx_primitive_state_;
    std::optional<RsxPointBridgeStats> rsx_point_bridge_;
    RsxPointRenderer point_renderer_=nullptr;
    bool owned_triangle_bridge_=false,owned_texture_bridge_=false;
    RsxPointRenderer prefix_line_renderer_=nullptr,prefix_strip_renderer_=nullptr,prefix_loop_renderer_=nullptr,prefix_triangles_renderer_=nullptr,prefix_triangle_strip_renderer_=nullptr,prefix_triangle_fan_renderer_=nullptr,prefix_quad_strip_renderer_=nullptr,prefix_quads_renderer_=nullptr,prefix_polygon_fill_renderer_=nullptr;
    RsxExperimentalPolygonCallbacks experimental_polygon_callbacks_{};
    std::optional<RsxDrawPrefixState> rsx_draw_prefix_;
    std::optional<RsxExperimentalHeadlessFlipState> experimental_prefix_flip_;
    std::optional<std::uint64_t> experimental_flip_sleep_pc_;
    std::optional<RsxStateReject> rsx_state_reject_;
    [[nodiscard]] Stop flip_append_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_sdk_flip_enqueue_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_xrgb_wait_flip_enqueue_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_indexed_wait_flip_enqueue_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] bool valid_rsx_indexed_completion_context(const Memory&,bool delivered,std::uint32_t published) const noexcept;
    [[nodiscard]] bool valid_rsx_indexed_second_completion_context(const Memory&,bool delivered=false,std::uint32_t published=0) const noexcept;
    [[nodiscard]] bool valid_xrgb_poll_sleep(const Memory&,bool completed=false) const noexcept;
    [[nodiscard]] bool valid_xrgb_completion_frame(const Memory&) const noexcept;
    [[nodiscard]] bool ready_xrgb_second_frame(const Memory&) const noexcept;
    [[nodiscard]] const RsxXrgbHeadlessReadback* active_xrgb_readback() const noexcept;
    [[nodiscard]] RsxXrgbHeadlessReadback* next_repeatable_readback() noexcept;
    [[nodiscard]] std::uint64_t xrgb_epoch() const noexcept {return rsx_xrgb_repeatable_frames_?rsx_fifo_stats_.publishes:1u;}

    [[nodiscard]] Stop gcm_xrgb_logical_timestamp_import(Ppu&, Memory&) noexcept;
    [[nodiscard]] Stop flip_waiting_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop sysutil_poll_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop sysutil_registry_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop display_setup_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop virtual_video_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_flip_handler_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_bind_tile_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_tile_info_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_tiled_pitch_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_debug_output_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_label_address_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_graphics_handler_import(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop gcm_first_segment_import(std::uint32_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] bool create_rsx_context(Memory&,std::uint32_t) noexcept;
    RsxMappedFifoStats rsx_fifo_stats_;
    // Internal local event port connected to one PPU queue. No asynchronous
    // producer yet: the idle profile does not invent interrupts or vblank.
    struct IdleRsxContext {
        static constexpr std::size_t queue_capacity=32;
        using Event=std::array<std::uint64_t,4>;
        std::uint32_t id,queue,port,mode;
        std::array<Event,queue_capacity> events{};
        std::size_t pending=0;
        bool fifo_ready=false;
        std::uint32_t fifo_get=0,fifo_ref=0;
    };
    std::optional<IdleRsxContext> rsx_context_;
    std::uint32_t rsx_context_generation_=0;
    [[nodiscard]] bool service_rsx_context(Memory&) noexcept;
    [[nodiscard]] Stop rsx_mapping_syscall(std::uint64_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop rsx_context_syscall(std::uint64_t,Ppu&,Memory&) noexcept;
    std::uint32_t rsx_handle_=0; // only one live local-memory resource
    std::uint32_t rsx_generation_=0; // never recycle a handle during this process
    [[nodiscard]] Stop rsx_resource_syscall(std::uint64_t number,Ppu&,Memory&) noexcept;
    bool rsxtimestamp_ram_output_enabled_=false;
    std::unique_ptr<RamOutput> ram_output_; // only allocated before execution in opt-in profile
    PrxImports imports_;
    std::uint64_t import_calls_=0, libc_bytes_=0;
    [[nodiscard]] Stop dispatch_import(PrxKind kind, Ppu& ppu, Memory& memory) noexcept;
    // Distinct opt-in scheduler. Never combine with the legacy single-context
    // wait/lock/device profiles; admitted CPUs share only the guest process.
    struct PpuThreadPair {
        enum class Child { absent,runnable,exited,reaped };
        struct ChildSlot {
            Ppu cpu{};Child state=Child::absent;
            std::size_t parent=0;
            std::uint64_t exit_value=0,tid=0,creator_id=0;
            bool tls_released=false,detached=false,wave_joinable=false,sequential_joinable=false;
            std::uint32_t priority=0;
        };
        std::array<ChildSlot,10> children{};
        struct JoinWait {std::size_t target;std::uint64_t out,pc;};
        std::array<std::optional<JoinWait>,11> joins{};
        std::array<std::uint8_t,Memory::worker_tls_limit> tls_image{};
        std::size_t context_limit=2,next_context=0;
        bool initialized=false,event_queues=false,sync_services=false,exit_wrapper=false,zombie_master_exit=false,detached_reuse=false,master_reaped=false,joinable_wave=false,multi_mutex=false,semaphore_enabled=false,sequential_reuse=false,semaphore_detached_first=false,semaphore_detached_pair=false,semaphore_detached_trio=false,semaphore_poster_joinable=false,semaphore_poster_second=false,semaphore_detached_final=false,semaphore_poster_overflow=false;
        [[nodiscard]] static constexpr std::uint64_t original_id(std::size_t i) noexcept {
            return i?0x1000001ull+i:main_thread_id;
        }
        [[nodiscard]] std::uint64_t id(std::size_t i) const noexcept {
            return i?children[i-1].tid:main_thread_id;
        }
        [[nodiscard]] Ppu& cpu(Ppu& main,std::size_t i) noexcept {return i?children[i-1].cpu:main;}
        [[nodiscard]] const Ppu& cpu(const Ppu& main,std::size_t i) const noexcept {return i?children[i-1].cpu:main;}
        [[nodiscard]] bool live(std::size_t i) const noexcept {
            return i<context_limit && (!i || children[i-1].state==Child::runnable || children[i-1].state==Child::exited);
        }
        [[nodiscard]] bool running(std::size_t i) const noexcept {
            return i<context_limit && (!i || children[i-1].state==Child::runnable);
        }
        [[nodiscard]] bool valid_owner(std::uint64_t owner) const noexcept {
            for(std::size_t i=0;i<context_limit;++i)if(owner==id(i) && running(i))return true;
            return false;
        }
        [[nodiscard]] bool admitted_child(const Ppu& p) const noexcept {
            for(std::size_t i=1;i<context_limit;++i)if(running(i) && &children[i-1].cpu==&p)return true;
            return false;
        }
        struct FlagWait {
            std::uint64_t id,mask,out,pc,timeout,sequence;
            std::uint32_t mode;
            std::optional<std::uint64_t> deadline;
        };
        // One wait belongs to exactly one context and can be completed only
        // by a real set/cancel/finite virtual deadline in the same process.
        std::array<std::optional<FlagWait>,11> flag_waits{};
        PpuPairFlagStats flag_stats{};
        std::uint64_t flag_sequence=0;
        struct MutexWait {
            std::uint64_t control,queue_id,owner,pc,timeout,sequence;
            std::optional<std::uint64_t> deadline;
        };
        std::array<std::optional<MutexWait>,11> mutex_waits{};
        PpuPairMutexStats mutex_stats{};
        PpuMutexMultiStats multi_mutex_stats{};
        std::uint64_t mutex_sequence=0;
        struct SemaphoreWait {std::uint64_t id,pc,timeout,sequence;std::optional<std::uint64_t> deadline;};
        std::array<std::optional<SemaphoreWait>,11> semaphore_waits{};
        std::array<SemaphoreState,32> semaphores{};
        std::size_t semaphore_count=0;std::uint32_t semaphore_generation=0;std::uint64_t semaphore_sequence=0;
        PpuSemaphoreStats semaphore_stats{};
        struct SleepWait {std::uint64_t pc,seconds,deadline;};
        std::array<std::optional<SleepWait>,11> sleep_waits{};
        PpuSleepStats sleep_stats{};
        PpuThreadExitStats exit_stats{};
        PpuZombieStats zombie_stats{};
        PpuDetachedReuseStats reuse_stats{};
        PpuJoinableWaveStats wave_stats{};
        PpuSequentialJoinStats sequential_stats{};
        static constexpr std::uint64_t reuse_limit=4;
        PpuThreadPairStats stats{};
        std::optional<PpuCreateProbe> last_create,last_accepted,last_poster;
    };
    std::optional<PpuThreadPair> thread_pair_;
    [[nodiscard]] Lv2Result run_thread_pair(Ppu&,Memory&,std::uint64_t);
    [[nodiscard]] Stop initialize_main_tls(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop pair_semaphore_syscall(std::uint64_t,Ppu&,Ppu&,Memory&,std::size_t) noexcept;
    // Single-main sparse ownership only; never shares a scheduler or waiters
    // with the independent thread-pair semaphore profile.
    bool sparse_owned_semaphore_enabled_=false;
    bool sparse_owned_semaphore_count_ops_enabled_=false;
    std::array<SemaphoreState,32> sparse_owned_semaphores_{};
    std::size_t sparse_owned_semaphore_count_=0;
    std::uint32_t sparse_owned_semaphore_generation_=0;
    [[nodiscard]] Stop sparse_owned_semaphore_syscall(std::uint64_t,Ppu&,Memory&) noexcept;
    void close_sparse_owned_semaphores() noexcept;

    [[nodiscard]] bool validate_pair_semaphore_wait(std::size_t,const Ppu&) const noexcept;
    [[nodiscard]] Stop pair_flag_syscall(std::uint64_t,Ppu&,Ppu&,Memory&,std::size_t) noexcept;
    [[nodiscard]] bool validate_pair_flag_wait(std::size_t,const Ppu&,const Memory&) const noexcept;
    void finish_pair_flag_wait(std::size_t,Ppu&,Memory&,std::uint64_t,std::uint32_t) noexcept;
    [[nodiscard]] bool advance_pair_deadline(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop capture_tty(Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop query_or_allocate_memory(std::uint64_t,Ppu&,Memory&) noexcept;
    [[nodiscard]] Stop pair_lwmutex_import(PrxKind,Ppu&,Ppu&,Memory&,std::size_t) noexcept;
    [[nodiscard]] bool validate_pair_mutex_wait(std::size_t,const Ppu&,const Memory&) const noexcept;
    [[nodiscard]] bool pair_mutex_lifecycle_safe(const Memory&,std::size_t) const noexcept;
    std::optional<CellTls> tls_;
    bool tls_ready_=false;
    std::optional<Lv2Result> terminal_;
    std::optional<Lv2Result> blocked_;
    std::uint64_t clock_us_ = 0, wake_us_ = 0;
public:
    explicit Lv2Process(std::optional<CellTls> tls={}) : tls_(tls) {}
    // Explicit host pre-entry setup for the modern static sparse ABI;
    // the old import-initialized path is unchanged unless selected here.
    [[nodiscard]] bool prepare_sparse_main_tls(Ppu&,Memory&,const ElfResult&) noexcept;
    // Read-only single-main priority from a validated process32 record at TLS preparation.
    [[nodiscard]] bool enable_main_priority_query() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !tls_ || main_priority_query_enabled_)return false;
        main_priority_query_enabled_=true;return true;
    }
    // Explicit read-only metadata of the sole owned main stack, not a
    // generic mapping or physical PS3 permission query.
    [[nodiscard]] bool enable_owned_main_stack_page_query() noexcept {
        if(main_cpu_ || thread_pair_ || owned_main_stack_page_query_enabled_)return false;
        owned_main_stack_page_query_enabled_=true;return true;
    }
    [[nodiscard]] bool tls_ready() const noexcept { return tls_ready_; }
    // Explicit pre-start, single-PPU high sparse data profile only.
    [[nodiscard]] bool enable_spu_resource_limits_reference() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_ || spu_resource_limits_reference_enabled_)return false;
        spu_resource_limits_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_image_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_resource_limits_reference_enabled_ || spu_image_reference_enabled_)return false;
        spu_image_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& spu_image_reference() const noexcept {return spu_image_reference_;}
    [[nodiscard]] bool enable_spu_group_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_resource_limits_reference_enabled_ || spu_group_reference_enabled_)return false;
        spu_group_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& spu_group_reference() const noexcept {return spu_group_reference_;}
    [[nodiscard]] bool enable_spu_thread_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_image_reference_enabled_ || !spu_group_reference_enabled_ || spu_thread_reference_enabled_)return false;
        spu_thread_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_thread_mapped_output_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_reference_enabled_ || !mmapper_search_map_enabled_ || spu_thread_mapped_output_reference_enabled_)return false;
        spu_thread_mapped_output_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& spu_thread_references() const noexcept {return spu_thread_references_;}
    [[nodiscard]] bool enable_spu_signal_config_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_reference_enabled_ || spu_signal_config_reference_enabled_)return false;
        spu_signal_config_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_owned_event_queue_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !tls_ || owned_event_queue_reference_enabled_)return false;
        owned_event_queue_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_user_event_connection_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_reference_enabled_ || !owned_event_queue_reference_enabled_ || spu_user_event_connection_reference_enabled_)return false;
        spu_user_event_connection_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_common_event_port_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_user_event_connection_reference_enabled_ || spu_common_event_port_reference_enabled_)return false;
        spu_common_event_port_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_group_exception_queue_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_reference_enabled_ || !owned_event_queue_reference_enabled_ ||
           spu_group_exception_queue_reference_enabled_)return false;
        spu_group_exception_queue_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_group_start_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_reference_enabled_ || spu_group_start_reference_enabled_)return false;
        spu_group_start_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_group_start_arguments_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_group_start_reference_enabled_ || spu_group_start_arguments_reference_enabled_)return false;
        spu_group_start_arguments_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_signal_wait_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_group_start_reference_enabled_ || !spu_signal_config_reference_enabled_ || spu_signal_wait_reference_enabled_)return false;
        spu_signal_wait_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_setup_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_mapped_output_reference_enabled_ || !spu_group_start_reference_enabled_ || !spu_signal_wait_reference_enabled_ || spu_owned_mapped_dma_setup_reference_enabled_)return false;
        spu_owned_mapped_dma_setup_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_get_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_setup_reference_enabled_ || spu_owned_mapped_dma_get_reference_enabled_)return false;
        spu_owned_mapped_dma_get_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_tag_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_get_reference_enabled_ || spu_owned_mapped_dma_tag_reference_enabled_)return false;
        spu_owned_mapped_dma_tag_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_second_get_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_tag_reference_enabled_ || spu_owned_mapped_dma_second_get_reference_enabled_)return false;
        spu_owned_mapped_dma_second_get_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_return_put_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_second_get_reference_enabled_ || spu_owned_mapped_dma_return_put_reference_enabled_)return false;
        spu_owned_mapped_dma_return_put_reference_enabled_=true;return true;
    }
    // Explicit, uncalibrated compatibility experiment; default remains strict.
    [[nodiscard]] bool enable_spu_sfx_reserved_input_experimental() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_return_put_reference_enabled_ || spu_sfx_reserved_input_experimental_enabled_)return false;
        spu_sfx_reserved_input_experimental_enabled_=true;return true;
    }
    [[nodiscard]] bool spu_sfx_reserved_input_experimental_used() const noexcept {return spu_sfx_reserved_input_experimental_used_;}
    [[nodiscard]] bool enable_spu_owned_mapped_dma_response_put_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_sfx_reserved_input_experimental_enabled_ || spu_owned_mapped_dma_response_put_reference_enabled_)return false;
        spu_owned_mapped_dma_response_put_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_owned_mapped_dma_sync_putf_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_owned_mapped_dma_response_put_reference_enabled_ || spu_owned_mapped_dma_sync_putf_reference_enabled_)return false;
        spu_owned_mapped_dma_sync_putf_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_group_decrementer_sync_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_group_start_reference_enabled_ || !spu_signal_wait_reference_enabled_ || spu_group_decrementer_sync_reference_enabled_)return false;
        spu_group_decrementer_sync_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_user_event_mailbox_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_signal_wait_reference_enabled_ || !spu_user_event_connection_reference_enabled_ || spu_user_event_mailbox_reference_enabled_)return false;
        spu_user_event_mailbox_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_thread_exit_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_user_event_mailbox_reference_enabled_ || spu_thread_exit_reference_enabled_)return false;
        spu_thread_exit_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& running_spu_references() const noexcept {return running_spu_references_;}
    [[nodiscard]] bool enable_owned_local_event_port_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !owned_event_queue_reference_enabled_ ||
           owned_local_event_port_reference_enabled_)return false;
        owned_local_event_port_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& owned_local_event_ports() const noexcept {return owned_local_event_ports_;}
    [[nodiscard]] bool enable_owned_event_receive_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ ||
           (!spu_user_event_mailbox_reference_enabled_ && !owned_local_event_port_reference_enabled_) || owned_event_receive_reference_enabled_)return false;
        owned_event_receive_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_owned_event_queue_quiescent_cleanup_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !owned_event_queue_reference_enabled_ || owned_event_queue_quiescent_cleanup_enabled_)return false;
        owned_event_queue_quiescent_cleanup_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_owned_event_tryreceive_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !owned_event_queue_reference_enabled_ || owned_event_tryreceive_reference_enabled_)return false;
        owned_event_tryreceive_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spu_group_join_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_thread_exit_reference_enabled_ || spu_group_join_reference_enabled_)return false;
        spu_group_join_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_joined_spu_cleanup_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !spu_group_join_reference_enabled_ || !spu_user_event_connection_reference_enabled_ || joined_spu_cleanup_reference_enabled_)return false;
        joined_spu_cleanup_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_joined_spu_image_close_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !joined_spu_cleanup_reference_enabled_ || joined_spu_image_close_reference_enabled_)return false;
        joined_spu_image_close_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_joined_spu_mapping_teardown_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !joined_spu_image_close_reference_enabled_ ||
           !spu_owned_mapped_dma_sync_putf_reference_enabled_ || !mmapper_teardown_reference_enabled_ || joined_spu_mapping_teardown_reference_enabled_)return false;
        joined_spu_mapping_teardown_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& owned_event_queues() const noexcept {return owned_event_queues_;}
    [[nodiscard]] bool enable_spurs_attribute_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !main_priority_query_enabled_ || !spu_resource_limits_reference_enabled_ || spurs_attribute_reference_enabled_)return false;
        spurs_attribute_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_spurs_prefix_reference() noexcept {
        if(main_cpu_ || tls_ready_ || !spurs_attribute_reference_enabled_ || spurs_prefix_reference_enabled_)return false;
        spurs_prefix_reference_enabled_=true;return true;
    }
    [[nodiscard]] const auto& spurs_attribute_reference() const noexcept {return spurs_attribute_reference_;}
    [[nodiscard]] const auto& spu_resource_limits() const noexcept {return spu_resource_limits_;}
    bool enable_sparse_spinlock_initialize() noexcept {
        if(main_cpu_ || thread_pair_ || sparse_spinlock_init_ || !tls_)return false;
        sparse_spinlock_init_=true;return true;
    }
    [[nodiscard]] std::uint32_t sparse_spinlock_initializations() const noexcept {
        return sparse_spinlock_initializations_;
    }
    // Distinct experimental profile: existing high-RW init prerequisite,
    // a single actual raw330 VA reservation, no backing or map/free path.
    [[nodiscard]] bool enable_mmapper_address_reservation() noexcept {
        if(main_cpu_ || thread_pair_ || !sparse_spinlock_init_ || mmapper_address_reservation_enabled_)return false;
        mmapper_address_reservation_enabled_=true;return true;
    }
    [[nodiscard]] const std::optional<MmapperAddressReservation>& mmapper_address_reservation() const noexcept {
        return mmapper_address_reservation_;
    }
    // Explicit uncontended initialized high-word HLE model. No wait,
    // try-lock or unlock behavior is admitted by this profile.
    [[nodiscard]] bool enable_sparse_spinlock_lock() noexcept {
        if(main_cpu_ || thread_pair_ || !mmapper_address_reservation_enabled_ || sparse_spinlock_lock_enabled_)return false;
        sparse_spinlock_lock_enabled_=true;return true;
    }
    [[nodiscard]] std::uint32_t sparse_spinlock_locks() const noexcept {return sparse_spinlock_locks_;}
    [[nodiscard]] bool sparse_spinlock_owned(std::uint64_t address) const noexcept {
        for(std::size_t i=0;i<sparse_spinlock_count_;++i)
            if(sparse_spinlocks_[i].address==address)return sparse_spinlocks_[i].held;
        return false;
    }
    // Explicit matching single-owner unlock, exact reference-model
    // held word and initialized ownership metadata required.
    [[nodiscard]] bool enable_sparse_spinlock_unlock() noexcept {
        if(main_cpu_ || thread_pair_ || !sparse_spinlock_lock_enabled_ || sparse_spinlock_unlock_enabled_)return false;
        sparse_spinlock_unlock_enabled_=true;return true;
    }
    [[nodiscard]] std::uint32_t sparse_spinlock_unlocks() const noexcept {return sparse_spinlock_unlocks_;}
    // Explicit one physical object, prior sparse startup/reservation
    // profile required. Mapping and free imports remain unsupported.
    [[nodiscard]] bool enable_mmapper_memory_object() noexcept {
        if(main_cpu_ || thread_pair_ || !sparse_spinlock_unlock_enabled_ || mmapper_memory_object_enabled_)return false;
        mmapper_memory_object_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mmapper_search_map() noexcept {
        if(main_cpu_ || thread_pair_ || !mmapper_memory_object_enabled_ || mmapper_search_map_enabled_)return false;
        mmapper_search_map_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mmapper_teardown_reference() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !mmapper_search_map_enabled_ || mmapper_teardown_reference_enabled_)return false;
        mmapper_teardown_reference_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mapped_lwmutex_create() noexcept {
        if(main_cpu_ || thread_pair_ || !mmapper_search_map_enabled_ || mapped_lwmutex_create_enabled_)return false;
        mapped_lwmutex_create_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mapped_lwmutex_lock() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_lwmutex_create_enabled_ || mapped_lwmutex_lock_enabled_)return false;
        mapped_lwmutex_lock_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_initial_tls_lwmutex_create() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_lwmutex_lock_enabled_ || tls_lwmutex_create_enabled_)return false;
        tls_lwmutex_create_enabled_=true;return true;
    }
    // Explicit alternative immutable sparse-image attributes for the same
    // owned startup TLS controls. No target, queue, or policy widening.
    [[nodiscard]] bool enable_tls_ro_lwmutex_attributes() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_lwmutex_create_enabled_ || tls_ro_lwmutex_attributes_enabled_)return false;
        tls_ro_lwmutex_attributes_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_initial_tls_second_lwmutex_create() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_lwmutex_create_enabled_ || tls_second_lwmutex_create_enabled_)return false;
        tls_second_lwmutex_create_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_initial_tls_third_lwmutex_create() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_second_lwmutex_create_enabled_ || tls_third_lwmutex_create_enabled_)return false;
        tls_third_lwmutex_create_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mapped_lwmutex_recursive_lock() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_third_lwmutex_create_enabled_ || mapped_lwmutex_recursive_lock_enabled_)return false;
        mapped_lwmutex_recursive_lock_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mapped_lwmutex_recursive_unlock() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_lwmutex_recursive_lock_enabled_ || mapped_lwmutex_recursive_unlock_enabled_)return false;
        mapped_lwmutex_recursive_unlock_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_mapped_lwmutex_final_unlock() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_lwmutex_recursive_unlock_enabled_ || mapped_lwmutex_final_unlock_enabled_)return false;
        mapped_lwmutex_final_unlock_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_initial_tls_second_lwmutex_lock() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_lwmutex_final_unlock_enabled_ || tls_second_lwmutex_lock_enabled_)return false;
        tls_second_lwmutex_lock_enabled_=true;return true;
    }
    // Explicit alternative stack pointer for the existing negative-only
    // stdout FSTAT path; no descriptor or stat metadata is synthesized.
    [[nodiscard]] bool enable_stdout_fstat_owned_stack() noexcept {
        if(main_cpu_ || thread_pair_ || !stdout_fstat_error_enabled_ || stdout_fstat_owned_stack_enabled_)return false;
        stdout_fstat_owned_stack_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_initial_tls_owned_lwmutex_operations() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_second_lwmutex_lock_enabled_ || tls_owned_lwmutex_operations_enabled_)return false;
        tls_owned_lwmutex_operations_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_rsxtimestamp_mapped_tty_capture() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_owned_lwmutex_operations_enabled_ || mapped_tty_capture_enabled_)return false;
        mapped_tty_capture_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_rsxtimestamp_mapped_ramfs_append() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_tty_capture_enabled_ || !rsxtimestamp_ram_output_enabled_ || !ram_output_ || mapped_ramfs_append_enabled_)return false;
        mapped_ramfs_append_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_rsxtimestamp_disconnected_pad_io() noexcept {
        if(main_cpu_ || thread_pair_ || !mapped_ramfs_append_enabled_ || disconnected_pad_io_enabled_)return false;
        disconnected_pad_io_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_rsxtimestamp_disconnected_pad_info() noexcept {
        if(main_cpu_ || thread_pair_ || !disconnected_pad_io_enabled_ || disconnected_pad_info_enabled_)return false;
        disconnected_pad_info_enabled_=true;return true;
    }
    [[nodiscard]] const std::optional<DisconnectedPadIo>& disconnected_pad_io() const noexcept {
        return disconnected_pad_io_;
    }
    [[nodiscard]] bool enable_extended_mmapper_allocation() noexcept {
        if(main_cpu_ || thread_pair_ || !disconnected_pad_io_enabled_ || extended_mmapper_allocation_enabled_)return false;
        extended_mmapper_allocation_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_second_mmapper_search_map() noexcept {
        if(main_cpu_ || thread_pair_ || !extended_mmapper_allocation_enabled_ || second_mmapper_search_map_enabled_)return false;
        second_mmapper_search_map_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_second_mmapper_gcm_io() noexcept {
        if(main_cpu_ || thread_pair_ || !second_mmapper_search_map_enabled_ || !gcm_first_segment_enabled_ ||
           second_mmapper_gcm_io_enabled_)return false;
        second_mmapper_gcm_io_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_gcm_label_address() noexcept {
        if(main_cpu_ || thread_pair_ || !second_mmapper_gcm_io_enabled_ || gcm_label_address_enabled_)return false;
        gcm_label_address_enabled_=true;return true;
    }
    [[nodiscard]] bool enable_gcm_graphics_handler() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_label_address_enabled_ || gcm_graphics_handler_ || !imports_.enable_module_opd_validation())return false;
        gcm_graphics_handler_.emplace();return true;
    }
    [[nodiscard]] bool enable_gcm_sdk_flip_enqueue() noexcept {
        if(main_cpu_ || thread_pair_ || !second_mmapper_gcm_io_enabled_ || !disconnected_pad_info_enabled_ ||
           !flip_append_ || gcm_sdk_flip_enqueue_enabled_)return false;
        gcm_sdk_flip_enqueue_enabled_=true;return true;
    }
    [[nodiscard]] const std::optional<MmapperMemoryObject>& second_mmapper_object() const noexcept {
        return second_mmapper_object_;
    }
    [[nodiscard]] const std::optional<MmapperMemoryObject>& mmapper_memory_object() const noexcept {
        return mmapper_memory_object_;
    }
    [[nodiscard]] bool enable_lwcond_reference() noexcept {
        if(main_cpu_ || thread_pair_ || lwcond_reference_enabled_)return false;
        lwcond_reference_enabled_=true;return true;
    }
    [[nodiscard]] std::span<const LwCondQueue> lwcond_queues() const noexcept {return {lwconds_.data(),lwcond_count_};}
    [[nodiscard]] bool enable_thread_pair() noexcept {
        if(main_cpu_ || thread_pair_ || sparse_owned_semaphore_enabled_ || lwcond_reference_enabled_ || main_priority_query_enabled_ || owned_main_stack_page_query_enabled_ || sparse_spinlock_init_ || !tls_ || !tls_->memsz || tls_->memsz>Memory::worker_tls_limit ||
           tls_->filesz>tls_->memsz || event_flags_enabled_ || ram_output_ || tty_large_capture_ || rsx_resources_)return false;
        thread_pair_.emplace();return true;
    }
    [[nodiscard]] bool enable_thread_pair_events() noexcept {
        if(!enable_thread_pair())return false;
        thread_pair_->event_queues=true;return true;
    }
    [[nodiscard]] bool enable_thread_pair_sync() noexcept {
        if(!enable_thread_pair_events())return false;
        thread_pair_->sync_services=true;return true;
    }
    [[nodiscard]] bool enable_thread_nested_sync() noexcept {
        if(!enable_thread_pair_sync())return false;
        thread_pair_->context_limit=3;return true;
    }
    [[nodiscard]] bool enable_thread_sibling_sync() noexcept {
        if(!enable_thread_nested_sync())return false;
        thread_pair_->context_limit=4;return true;
    }
    [[nodiscard]] bool enable_thread_third_sibling_sync() noexcept {
        if(!enable_thread_sibling_sync())return false;
        thread_pair_->context_limit=5;return true;
    }
    [[nodiscard]] bool enable_thread_fourth_sibling_sync() noexcept {
        if(!enable_thread_third_sibling_sync())return false;
        thread_pair_->context_limit=6;return true;
    }
    [[nodiscard]] bool enable_thread_fifth_sibling_sync() noexcept {
        if(!enable_thread_fourth_sibling_sync())return false;
        thread_pair_->context_limit=7;return true;
    }
    [[nodiscard]] bool enable_thread_fifth_sibling_exit() noexcept {
        if(!enable_thread_fifth_sibling_sync())return false;
        thread_pair_->exit_wrapper=true;return true;
    }
    [[nodiscard]] bool enable_thread_fifth_sibling_zombies() noexcept {
        if(!enable_thread_fifth_sibling_exit())return false;
        thread_pair_->zombie_master_exit=true;return true;
    }
    [[nodiscard]] bool enable_thread_detached_reuse() noexcept {
        if(!enable_thread_fifth_sibling_zombies())return false;
        thread_pair_->detached_reuse=true;return true;
    }
    [[nodiscard]] const PpuDetachedReuseStats* thread_pair_reuse_stats() const noexcept {
        return thread_pair_&&thread_pair_->detached_reuse?&thread_pair_->reuse_stats:nullptr;
    }
    [[nodiscard]] bool enable_thread_detached_pair() noexcept {
        if(!enable_thread_detached_reuse())return false;
        thread_pair_->context_limit=8;return true;
    }
    [[nodiscard]] bool enable_thread_detached_trio() noexcept {
        if(!enable_thread_detached_pair())return false;
        thread_pair_->context_limit=9;return true;
    }
    [[nodiscard]] bool enable_thread_detached_quartet() noexcept {
        if(!enable_thread_detached_trio())return false;
        thread_pair_->context_limit=10;return true;
    }
    [[nodiscard]] bool enable_thread_joinable_wave() noexcept {
        if(!enable_thread_detached_quartet())return false;
        thread_pair_->context_limit=11;thread_pair_->joinable_wave=true;return true;
    }
    [[nodiscard]] bool thread_pair_detached_quartet_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=10;
    }
    [[nodiscard]] bool enable_thread_multi_mutex() noexcept {
        if(!enable_thread_joinable_wave())return false;
        thread_pair_->multi_mutex=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphores() noexcept {
        if(!enable_thread_multi_mutex())return false;
        thread_pair_->semaphore_enabled=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_reuse() noexcept {
        if(!enable_thread_semaphores())return false;
        thread_pair_->sequential_reuse=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_detached() noexcept {
        if(!enable_thread_semaphore_reuse())return false;
        thread_pair_->semaphore_detached_first=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_detached_pair() noexcept {
        if(!enable_thread_semaphore_detached())return false;
        thread_pair_->semaphore_detached_pair=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_detached_trio() noexcept {
        if(!enable_thread_semaphore_detached_pair())return false;
        thread_pair_->semaphore_detached_trio=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_poster_joinable() noexcept {
        if(!enable_thread_semaphore_detached_trio())return false;
        thread_pair_->semaphore_poster_joinable=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_poster_second() noexcept {
        if(!enable_thread_semaphore_poster_joinable())return false;
        thread_pair_->semaphore_poster_second=true;return true;
    }
    [[nodiscard]] bool enable_thread_semaphore_detached_final() noexcept {
        if(!enable_thread_semaphore_poster_second())return false;
        thread_pair_->semaphore_detached_final=true;return true;
    }
    [[nodiscard]] const PpuSequentialJoinStats* sequential_join_stats() const noexcept {
        return thread_pair_&&thread_pair_->sequential_reuse?&thread_pair_->sequential_stats:nullptr;
    }
    [[nodiscard]] bool sequential_join_live() const noexcept {
        return thread_pair_&&thread_pair_->sequential_reuse&&thread_pair_->children[0].sequential_joinable&&thread_pair_->live(1);
    }
    [[nodiscard]] bool enable_thread_semaphore_poster_overflow() noexcept {
        if(!enable_thread_semaphore_detached_final())return false;
        thread_pair_->semaphore_poster_overflow=true;return true;
    }
    [[nodiscard]] const PpuSemaphoreStats* semaphore_stats() const noexcept {
        return thread_pair_&&thread_pair_->semaphore_enabled?&thread_pair_->semaphore_stats:nullptr;
    }
    [[nodiscard]] bool enable_sparse_owned_semaphores() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !tls_ || !mmapper_search_map_enabled_ || sparse_owned_semaphore_enabled_)return false;
        sparse_owned_semaphore_enabled_=true;return true;
    }
    // Separate immediate count operations; the single-main profile never creates waiters.
    [[nodiscard]] bool enable_sparse_owned_semaphore_count_ops() noexcept {
        if(main_cpu_ || thread_pair_ || tls_ready_ || !sparse_owned_semaphore_enabled_ || sparse_owned_semaphore_count_ops_enabled_)return false;
        sparse_owned_semaphore_count_ops_enabled_=true;return true;
    }
    [[nodiscard]] std::span<const SemaphoreState> semaphores() const noexcept {
        if(!thread_pair_)return {sparse_owned_semaphores_.data(),sparse_owned_semaphore_count_};
        return {thread_pair_->semaphores.data(),thread_pair_->semaphore_count};
    }
    [[nodiscard]] std::size_t semaphore_waiters() const noexcept {
        std::size_t count=0;if(thread_pair_)for(const auto& w:thread_pair_->semaphore_waits)if(w)++count;return count;
    }
    [[nodiscard]] std::optional<PpuSemaphoreWaitProbe> semaphore_wait_probe(std::size_t context) const noexcept {
        if(!thread_pair_ || context>=thread_pair_->context_limit || !thread_pair_->semaphore_waits[context])return {};
        const auto& q=*thread_pair_;const auto& w=*q.semaphore_waits[context];
        return PpuSemaphoreWaitProbe{q.id(context),w.id,w.timeout,w.sequence,w.deadline};
    }
    [[nodiscard]] const PpuMutexMultiStats* thread_pair_multi_mutex_stats() const noexcept {
        return thread_pair_&&thread_pair_->multi_mutex?&thread_pair_->multi_mutex_stats:nullptr;
    }
    [[nodiscard]] const PpuJoinableWaveStats* thread_pair_wave_stats() const noexcept {
        return thread_pair_&&thread_pair_->joinable_wave?&thread_pair_->wave_stats:nullptr;
    }
    [[nodiscard]] bool thread_pair_wave_live() const noexcept {
        if(!thread_pair_ || !thread_pair_->joinable_wave)return false;
        const auto& q=*thread_pair_;
        for(std::size_t i=1;i<q.context_limit;++i)if(q.children[i-1].wave_joinable&&q.live(i))return true;
        return false;
    }
    [[nodiscard]] bool thread_pair_detached_trio_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=9;
    }
    [[nodiscard]] bool thread_pair_detached_fourth_live() const noexcept {
        return thread_pair_&&thread_pair_->detached_reuse&&thread_pair_->children[8].detached&&thread_pair_->running(9);
    }
    [[nodiscard]] bool thread_pair_detached_pair_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=8;
    }
    [[nodiscard]] bool thread_pair_detached_third_live() const noexcept {
        return thread_pair_&&thread_pair_->detached_reuse&&thread_pair_->children[7].detached&&thread_pair_->running(8);
    }
    [[nodiscard]] std::size_t thread_pair_detached_count() const noexcept {
        if(!thread_pair_ || !thread_pair_->detached_reuse)return 0;
        const auto& q=*thread_pair_;std::size_t count=0;
        for(std::size_t i=1;i<q.context_limit;++i)if(q.children[i-1].detached&&q.running(i))++count;
        return count;
    }
    [[nodiscard]] bool thread_pair_detached_live() const noexcept {
        return thread_pair_detached_count()!=0;
    }
    [[nodiscard]] bool thread_pair_detached_second_live() const noexcept {
        return thread_pair_&&thread_pair_->detached_reuse&&thread_pair_->children[6].detached&&thread_pair_->running(7);
    }
    [[nodiscard]] const PpuZombieStats* thread_pair_zombie_stats() const noexcept {
        return thread_pair_&&thread_pair_->zombie_master_exit?&thread_pair_->zombie_stats:nullptr;
    }
    [[nodiscard]] std::size_t thread_pair_orphan_zombies() const noexcept {
        if(!thread_pair_ || !thread_pair_->zombie_master_exit)return 0;
        const auto& q=*thread_pair_;
        if(!q.master_reaped && q.children[0].state!=PpuThreadPair::Child::exited && q.children[0].state!=PpuThreadPair::Child::reaped)return 0;
        std::size_t count=0;
        for(std::size_t i=2;i<q.context_limit;++i)
            if(q.children[i-1].parent==1 && q.children[i-1].creator_id==PpuThreadPair::original_id(1) && q.children[i-1].state==PpuThreadPair::Child::exited && q.children[i-1].tls_released)++count;
        return count;
    }
    [[nodiscard]] const PpuThreadExitStats* thread_pair_exit_stats() const noexcept {
        return thread_pair_&&thread_pair_->exit_wrapper?&thread_pair_->exit_stats:nullptr;
    }
    [[nodiscard]] bool thread_pair_fifth_sibling_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=7;
    }
    [[nodiscard]] bool thread_pair_fifth_sibling_live() const noexcept {
        return thread_pair_&&thread_pair_->live(6);
    }
    [[nodiscard]] bool thread_pair_fourth_sibling_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=6;
    }
    [[nodiscard]] bool thread_pair_fourth_sibling_live() const noexcept {
        return thread_pair_&&thread_pair_->live(5);
    }
    [[nodiscard]] bool thread_pair_third_sibling_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=5;
    }
    [[nodiscard]] bool thread_pair_third_sibling_live() const noexcept {
        return thread_pair_&&thread_pair_->live(4);
    }
    [[nodiscard]] bool thread_pair_nested_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=3;
    }
    [[nodiscard]] bool thread_pair_sibling_enabled() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=4;
    }
    [[nodiscard]] bool thread_pair_sibling_live() const noexcept {
        return thread_pair_&&thread_pair_->live(3);
    }
    [[nodiscard]] const PpuSleepStats* thread_pair_sleep_stats() const noexcept {
        return thread_pair_&&thread_pair_->context_limit>=5?&thread_pair_->sleep_stats:nullptr;
    }
    [[nodiscard]] std::size_t thread_pair_sleep_waiters() const noexcept {
        std::size_t count=0;if(thread_pair_)for(const auto& w:thread_pair_->sleep_waits)if(w)++count;return count;
    }
    [[nodiscard]] const PpuCreateProbe* last_pair_create_probe() const noexcept {
        return thread_pair_&&thread_pair_->last_create?&*thread_pair_->last_create:nullptr;
    }
    [[nodiscard]] const PpuCreateProbe* last_pair_accepted_create() const noexcept {
        return thread_pair_&&thread_pair_->last_accepted?&*thread_pair_->last_accepted:nullptr;
    }
    [[nodiscard]] bool thread_pair_nested_live() const noexcept {
        return thread_pair_&&thread_pair_->live(2);
    }
    [[nodiscard]] bool thread_pair_worker_waiting() const noexcept {
        return thread_pair_&&(thread_pair_->joins[1]||thread_pair_->flag_waits[1]||thread_pair_->mutex_waits[1]||thread_pair_->sleep_waits[1]||thread_pair_->semaphore_waits[1]);
    }
    [[nodiscard]] const PpuPairMutexStats* thread_pair_mutex_stats() const noexcept {
        return thread_pair_&&thread_pair_->sync_services?&thread_pair_->mutex_stats:nullptr;
    }
    [[nodiscard]] std::size_t thread_pair_mutex_waiters() const noexcept {
        std::size_t count=0;if(thread_pair_)for(const auto& w:thread_pair_->mutex_waits)if(w)++count;return count;
    }
    [[nodiscard]] const PpuPairFlagStats* thread_pair_flag_stats() const noexcept {
        return thread_pair_&&thread_pair_->event_queues?&thread_pair_->flag_stats:nullptr;
    }
    [[nodiscard]] std::size_t thread_pair_flag_waiters() const noexcept {
        std::size_t count=0;if(thread_pair_)for(const auto& w:thread_pair_->flag_waits)if(w)++count;return count;
    }
    [[nodiscard]] const PpuThreadPairStats* thread_pair_stats() const noexcept {
        return thread_pair_?&thread_pair_->stats:nullptr;
    }
    [[nodiscard]] bool thread_pair_worker_live() const noexcept {
        return thread_pair_ && thread_pair_->live(1);
    }
    [[nodiscard]] bool thread_pair_main_waiting() const noexcept {
        return thread_pair_ && (thread_pair_->joins[0] || thread_pair_->flag_waits[0] || thread_pair_->mutex_waits[0] || thread_pair_->sleep_waits[0] || thread_pair_->semaphore_waits[0]);
    }
    static constexpr std::uint32_t guest_pid = 1;
    static constexpr std::uint64_t libc_call_limit=1u<<20, libc_process_limit=64u<<20;
    bool enable_event_flags(bool immediate=false,bool timed=false,bool cancel=false) noexcept {
        if(main_cpu_ || thread_pair_ || event_flags_enabled_ || (timed && !immediate) || (cancel && !timed))return false;
        event_flags_enabled_=true;event_flag_immediate_=immediate;event_flag_timed_=timed;event_flag_cancel_=cancel;return true;
    }
    [[nodiscard]] const EventFlagStats& event_flag_stats() const noexcept {return event_flag_stats_;}
    [[nodiscard]] std::span<const EventFlagState> event_flags() const noexcept {
        return {event_flags_.data(),event_flag_count_};
    }
    bool enable_large_tty(){
        if(main_cpu_ || thread_pair_ || tty_large_capture_)return false;
        tty_large_capture_=std::make_unique<TtyByte[]>(tty_large_capture_limit);return true;
    }
    [[nodiscard]] std::size_t tty_capacity() const noexcept {
        return tty_large_capture_?tty_large_capture_limit:tty_capture_limit;
    }
    bool enable_ram_output(){
        if(main_cpu_ || thread_pair_ || ram_output_)return false;
        ram_output_=std::make_unique<RamOutput>();return true;
    }
    bool enable_rsxtimestamp_ram_output(){
        if(main_cpu_ || thread_pair_ || ram_output_ || !mapped_lwmutex_create_enabled_)return false;
        ram_output_=std::make_unique<RamOutput>(RamOutput::Profile::rsxtimestamp_append);
        rsxtimestamp_ram_output_enabled_=true;return true;
    }
    bool enable_rsxtimestamp_virtual_chmod() noexcept {
        if(main_cpu_ || thread_pair_ || !rsxtimestamp_ram_output_enabled_ || !ram_output_)return false;
        return ram_output_->enable_virtual_chmod();
    }
    bool enable_rsxtimestamp_virtual_fstat() noexcept {
        if(main_cpu_ || thread_pair_ || !rsxtimestamp_ram_output_enabled_ || !ram_output_ || !mapped_lwmutex_recursive_unlock_enabled_)return false;
        return ram_output_->enable_virtual_fstat();
    }
    bool enable_rsxtimestamp_virtual_lseek() noexcept {
        if(main_cpu_ || thread_pair_ || !rsxtimestamp_ram_output_enabled_ || !ram_output_ || !mapped_lwmutex_recursive_unlock_enabled_)return false;
        return ram_output_->enable_virtual_lseek();
    }
    bool enable_rsxtimestamp_stdout_fstat_error() noexcept {
        if(main_cpu_ || thread_pair_ || !tls_second_lwmutex_lock_enabled_ || !rsxtimestamp_ram_output_enabled_ || !ram_output_ || stdout_fstat_error_enabled_)return false;
        stdout_fstat_error_enabled_=true;return true;
    }
    [[nodiscard]] std::uint64_t stdout_fstat_errors() const noexcept {return stdout_fstat_errors_;}
    bool enable_rsx_resources() noexcept {
        if(main_cpu_ || thread_pair_ || rsx_resources_)return false;
        rsx_resources_=true;return true;
    }
    bool enable_rsx_idle_context() noexcept {
        if(main_cpu_ || thread_pair_ || rsx_resources_)return false;
        rsx_resources_=true;rsx_idle_context_=true;return true;
    }
    bool enable_rsx_mapped_fifo() noexcept {
        if(!enable_rsx_idle_context())return false;
        rsx_mapped_fifo_=true;return true;
    }
    bool enable_gcm_first_segment() noexcept {
        if(!enable_rsx_mapped_fifo())return false;
        gcm_first_segment_enabled_=true;return true;
    }
    bool enable_virtual_video() noexcept {
        if(!enable_gcm_first_segment())return false;
        virtual_video_.emplace();return true;
    }
    // Explicit side-effect-free availability query for the one declared
    // virtual mode, independently of physical display capabilities.
    bool enable_virtual_video_availability() noexcept {
        if(main_cpu_ || thread_pair_ || !virtual_video_ || virtual_video_availability_enabled_)return false;
        virtual_video_availability_enabled_=true;return true;
    }
    bool enable_display_setup() noexcept {
        if(!enable_virtual_video())return false;
        display_setup_.emplace();return true;
    }
    bool enable_sysutil_registry() noexcept {
        if(!enable_display_setup())return false;
        sysutil_registry_.emplace();return true;
    }
    bool enable_sysutil_pending_queue() noexcept {
        if(!enable_sysutil_registry())return false;
        sysutil_pending_.emplace();return true;
    }
    // Explicit in-process producer seam; no CLI, host event or automatic
    // producer yet. Allows deterministic testing of the actual pending path.
    [[nodiscard]] bool enqueue_sysutil_command(SysutilCommand command) noexcept {
        if(!sysutil_pending_ || terminal_ || sysutil_pending_->pending==SysutilPendingQueue::capacity)return false;
        sysutil_pending_->commands[sysutil_pending_->pending++]=command;return true;
    }
    bool enable_flip_waiting() noexcept {
        if(!enable_sysutil_pending_queue())return false;
        flip_waiting_.emplace();return true;
    }
    bool enable_flip_append() noexcept {
        if(!enable_flip_waiting())return false;
        flip_append_.emplace();return true;
    }
    // Explicit capture-only profile: depth/stencil compression tag metadata
    // must not coexist with any surface/raster/shader/renderer profile.
    bool enable_static1_metadata_prefix(const Static1CaptureSource& expected) noexcept {
        if(!enable_static1_live_fifo_validation(expected))return false;
        static1_metadata_prefix_.emplace();
        return true;
    }
    bool enable_static1_live_fifo_validation(const Static1CaptureSource& expected) noexcept {
        if(!enable_gcm_flip_handler())return false;
        static1_capture_expected_=expected;
        static1_live_fifo_observation_.emplace();
        return true;
    }
    bool enable_gcm_flip_handler() noexcept {
        if(!enable_gcm_depth_tile_metadata())return false;
        gcm_flip_handler_.emplace();return true;
    }
    bool enable_gcm_depth_tile_metadata() noexcept {
        if(rsx_raster_state_ || !enable_gcm_bind_tile())return false;
        gcm_depth_tile_metadata_enabled_=true;return true;
    }
    bool enable_gcm_bind_tile() noexcept {
        if(!enable_gcm_tile_info())return false;
        gcm_bind_tile_enabled_=true;return true;
    }
    bool enable_gcm_tile_info() noexcept {
        if(!enable_gcm_tiled_pitch())return false;
        gcm_tile_info_.emplace();return true;
    }
    bool enable_gcm_tiled_pitch() noexcept {
        if(!enable_gcm_debug_output())return false;
        gcm_tiled_pitch_enabled_=true;return true;
    }
    bool enable_gcm_debug_output() noexcept {
        if(!enable_flip_append())return false;
        gcm_debug_output_.emplace();return true;
    }
    bool enable_rsx_raster_state() noexcept {
        if(gcm_depth_tile_metadata_enabled_ || !enable_flip_append())return false;
        rsx_raster_state_.emplace();return true;
    }
    bool enable_rsx_transform_state() noexcept {
        if(!enable_rsx_raster_state())return false;
        rsx_transform_state_.emplace();return true;
    }
    bool enable_rsx_shader_parameters() noexcept {
        if(!enable_rsx_transform_state())return false;
        rsx_shader_parameters_.emplace();return true;
    }
    bool enable_rsx_vertex_arrays() noexcept {
        if(!enable_rsx_shader_parameters())return false;
        rsx_vertex_arrays_.emplace();return true;
    }
    bool enable_rsx_fragment_binding() noexcept {
        if(!enable_rsx_vertex_arrays())return false;
        rsx_fragment_binding_.emplace();return true;
    }
    bool enable_rsx_surface_state() noexcept {
        if(!enable_rsx_fragment_binding())return false;
        rsx_surface_state_.emplace();return true;
    }
    bool enable_rsx_clear_state() noexcept {
        if(!enable_rsx_surface_state())return false;
        rsx_clear_state_.emplace();return true;
    }
    // Explicit owned descriptor/depth-only clear diagnostic; never a
    // renderer or game route. The existing nested enable chain prevents
    // combining this with any other RSX resource profile.
    bool enable_rsx_xrgb_clear_probe() noexcept {
        if(!enable_rsx_clear_state())return false;
        rsx_xrgb_clear_probe_=true;return true;
    }
    bool enable_rsx_xrgb_local_report_model() noexcept {
        if(!enable_rsx_xrgb_clear_probe())return false;
        rsx_local_report_model_.emplace();return true;
    }
    // Explicit, isolated *model* only. No CLI, renderer, physical alpha/X
    // storage, backend-label completion, or flip semantics are established.
    bool enable_rsx_xrgb_preserve_storage_model() noexcept {
        if(!enable_rsx_xrgb_local_report_model())return false;
        rsx_xrgb_preserve_storage_model_.emplace();return true;
    }
    // Caller explicitly owns one aligned slot; slot 1 is reserved by the
    // separate flip semaphore path and not admissible here.
    // Explicit no-work startup barrier, separate from report/clear/flip.
    // Label1 is reserved for the existing flip semaphore and not admitted.
    bool enable_rsx_idle_barrier_model(std::uint32_t owned_index) noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_first_segment_enabled_ || owned_index>=256 || owned_index==1 ||
           rsx_idle_barrier_model_ || rsx_xrgb_clear_probe_ || rsx_xrgb_backend_label_model_ ||
           rsx_point_bridge_ || static1_capture_expected_)return false;
        rsx_idle_barrier_model_.emplace(RsxIdleBarrierModel{owned_index,{}});return true;
    }
    // Explicit register metadata only; no shading or interpolation execution.
    bool enable_rsx_shade_model_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_shade_model_metadata_enabled_)return false;
        rsx_shade_model_metadata_enabled_=true;return true;
    }
    // Explicit winding-register metadata only; no face classification/culling.
    bool enable_rsx_front_face_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_front_face_metadata_enabled_)return false;
        rsx_front_face_metadata_enabled_=true;return true;
    }
    // Metadata-only XRGB is disjoint from the previous preserve-X model.
    // It admits a fully validated local descriptor, not any pixel writes.
    bool enable_rsx_xrgb_descriptor_metadata() noexcept {
        if(main_cpu_ || !rsx_surface_state_ || rsx_xrgb_descriptor_metadata_enabled_ ||
           rsx_xrgb_clear_probe_ || rsx_point_bridge_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_xrgb_descriptor_metadata_enabled_=true;return true;
    }
    // Explicit cache-invalidation event generations, not a physical cache.
    bool enable_rsx_texture_cache_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_texture_cache_metadata_enabled_ ||
           rsx_point_bridge_ || rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_texture_cache_metadata_enabled_=true;return true;
    }
    bool enable_rsx_texture_descriptor_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_texture_metadata_ || rsx_point_bridge_ ||
           rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_texture_metadata_.emplace();return true;
    }
    // Explicit no-draw full-mask F3 clear. Requires the generic backed
    // XRGB descriptor gate, disjoint from the timestamp/report model.
    bool enable_generic_xrgb_preserve_clear() noexcept {
        if(main_cpu_ || !rsx_xrgb_descriptor_metadata_enabled_ || !rsx_clear_state_ ||
           rsx_generic_xrgb_clear_model_ || rsx_xrgb_clear_probe_ || rsx_point_bridge_ ||
           headless_flip_ || static1_capture_expected_)return false;
        rsx_generic_xrgb_clear_model_.emplace();return true;
    }
    // Explicit near/far clip, Z-clamp and ignore-W boolean metadata.
    // No homogeneous clipping, depth clamping or draw interpretation.
    bool enable_rsx_depth_control_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_depth_control_metadata_enabled_ ||
           rsx_point_bridge_ || rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_depth_control_metadata_enabled_=true;return true;
    }
    // Explicit origin-zero viewport clip rectangles, no coverage rules.
    bool enable_rsx_viewport_clip_metadata() noexcept {
        if(main_cpu_ || !rsx_raster_state_ || rsx_viewport_clip_metadata_enabled_ ||
           rsx_point_bridge_ || rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_viewport_clip_metadata_enabled_=true;return true;
    }
    // Explicit no-draw local FP literal transfer model. Only canonical
    // bounded InlineTransfer groups with a following real FP bind and
    // validated program/literal layout can stage raw local writes.
    bool enable_rsx_inline_literal_transfer() noexcept {
        if(main_cpu_ || !rsx_fragment_binding_ || rsx_inline_literal_model_ || rsx_point_bridge_ ||
           rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_inline_literal_model_.emplace();return true;
    }
    // Explicit no-draw local FP binding metadata: full-precision,
    // bounded validated program, exact active texture coordinate controls.
    // Requires independent literal-only model; legacy 256-byte path intact.
    bool enable_rsx_fragment_bind64_metadata() noexcept {
        if(main_cpu_ || !rsx_fragment_binding_ || !rsx_inline_literal_model_ || rsx_fragment_bind64_metadata_enabled_ ||
           rsx_point_bridge_ || rsx_xrgb_clear_probe_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_fragment_bind64_metadata_enabled_=true;return true;
    }
    bool enable_rsx_indexed_metadata() noexcept {
        if(main_cpu_ || !rsx_fragment_bind64_metadata_enabled_ || !rsx_vertex_arrays_ || !rsx_shader_parameters_ ||
           rsx_indexed_metadata_ || rsx_point_bridge_ || rsx_xrgb_clear_probe_ || headless_flip_)return false;
        rsx_indexed_metadata_.emplace();return true;
    }
    // Explicit, non-physical profile; never implied by installing a renderer.
    bool enable_rsx_reference_init_ideal_rne() noexcept {
        if(main_cpu_ || rsx_reference_init_ideal_rne_enabled_ || !rsx_indexed_metadata_ || !rsx_indexed_renderer_ || !gcm_first_segment_enabled_)return false;
        rsx_reference_init_ideal_rne_enabled_=true;return true;
    }
    bool enable_rsx_font_metadata() noexcept {
        if(main_cpu_ || rsx_font_metadata_enabled_ || !rsx_indexed_renderer_ || rsx_indexed_draw_limit_!=2)return false;
        rsx_font_metadata_enabled_=true;return true;
    }
    // Metadata-only opt-in remains a strict refusal unless a separate
    // ideal font renderer is explicitly installed before execution.
    bool enable_rsx_font_renderer(RsxFontRenderer renderer) noexcept {
        if(main_cpu_ || !renderer || !rsx_font_metadata_enabled_ || rsx_font_renderer_)return false;
        rsx_font_renderer_=renderer;rsx_font_bridge_stats_.emplace();return true;
    }
    // Distinct caller-owned font completion slot; the startup idle
    // slot and display-flip semaphore remain independently reserved.
    bool enable_rsx_indexed_backend_label_model(std::uint32_t owned_index) noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_font_renderer_ || !rsx_reference_init_ideal_rne_enabled_ ||
           !rsx_idle_barrier_model_ || owned_index>=256 || owned_index==1 ||
           owned_index==rsx_idle_barrier_model_->owned_index || rsx_indexed_backend_label_model_ ||
           rsx_xrgb_backend_label_model_ || rsx_local_report_model_ || headless_flip_ || static1_capture_expected_)return false;
        rsx_indexed_backend_label_model_.emplace(RsxIndexedBackendLabelModel{owned_index,{}});return true;
    }
    // Independent one-shot logical submission. No implicit upgrade from
    // either SDK enqueue or the indexed/font renderer.
    bool enable_rsx_indexed_flip_submission() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_sdk_flip_enqueue_enabled_ || !rsx_indexed_backend_label_model_ ||
           !flip_waiting_ || !display_setup_ || rsx_indexed_flip_submission_enabled_ ||
           headless_flip_ || experimental_prefix_flip_ || rsx_xrgb_headless_readback_)return false;
        rsx_indexed_flip_submission_enabled_=true;return true;
    }
    // Independently enable the SDK wait command append, not flip completion.
    bool enable_gcm_indexed_wait_flip_enqueue() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_flip_submission_enabled_ || gcm_indexed_wait_flip_enqueue_enabled_)return false;
        gcm_indexed_wait_flip_enqueue_enabled_=true;return true;
    }
    [[nodiscard]] const auto& gcm_indexed_wait_flip_ea() const noexcept {return gcm_indexed_wait_flip_ea_;}
    // Explicit caller-injected event, never an automatic completion at enqueue.
    bool enable_rsx_indexed_flip_completion_model() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_indexed_wait_flip_enqueue_enabled_ || rsx_indexed_flip_completion_model_)return false;
        rsx_indexed_flip_completion_model_.emplace();return true;
    }
    [[nodiscard]] bool deliver_rsx_indexed_completion(Ppu&,Memory&,std::uint32_t context_id,
        std::uint32_t buffer_id,std::uint32_t flip_io) noexcept;
    // A diagnostic prefix boundary only. It stops before the unsupported
    // remainder of the next publication, leaving full-batch count unchanged.
    bool enable_rsx_indexed_wait_acquire_prefix() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_flip_completion_model_ || rsx_indexed_wait_acquire_prefix_enabled_ || rsx_indexed_second_draw_enabled_)return false;
        rsx_indexed_wait_acquire_prefix_enabled_=true;return true;
    }
    [[nodiscard]] const auto& rsx_indexed_flip_completion_model() const noexcept {return rsx_indexed_flip_completion_model_;}
    // Separate bounded second indexed/font transaction, disjoint owned target.
    bool enable_rsx_indexed_second_draw() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_flip_completion_model_ || rsx_indexed_wait_acquire_prefix_enabled_ || rsx_indexed_second_draw_enabled_)return false;
        rsx_indexed_second_draw_enabled_=true;return true;
    }
    [[nodiscard]] const auto& rsx_indexed_second_draw() const noexcept {return rsx_indexed_second_draw_;}
    // Bounded second SDK append after a real completed first acquire and
    // disjoint second draw. No automatic PUT, completion or host present.
    bool enable_gcm_indexed_second_flip_enqueue() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_second_draw_enabled_ || gcm_indexed_second_flip_enqueue_enabled_)return false;
        gcm_indexed_second_flip_enqueue_enabled_=true;return true;
    }
    bool enable_rsx_indexed_second_flip_submission() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_indexed_second_flip_enqueue_enabled_ || rsx_indexed_second_flip_submission_enabled_)return false;
        rsx_indexed_second_flip_submission_enabled_=true;return true;
    }
    // Retain first historical wait, completion and acquire witnesses.
    // Append a second wait only: never synthesize its completion.
    bool enable_gcm_indexed_second_wait_flip_enqueue() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_second_flip_submission_enabled_ || gcm_indexed_second_wait_flip_enqueue_enabled_)return false;
        gcm_indexed_second_wait_flip_enqueue_enabled_=true;return true;
    }
    [[nodiscard]] const auto& gcm_indexed_second_wait_flip_ea() const noexcept {return gcm_indexed_second_wait_flip_ea_;}
    // Explicit, one-shot host logical status event for the second owned
    // pending submission. No write/rearm of the already-zero wait slot,
    // no acquire or third draw, no automatic or physical completion.
    bool enable_rsx_indexed_second_completion() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_indexed_second_wait_flip_enqueue_enabled_ || rsx_indexed_second_completion_enabled_)return false;
        rsx_indexed_second_completion_enabled_=true;return true;
    }
    [[nodiscard]] bool deliver_rsx_indexed_second_completion(Ppu&,Memory&,std::uint32_t context_id,
        std::uint32_t buffer_id,std::uint32_t flip_io) noexcept;
    [[nodiscard]] const auto& rsx_indexed_second_completion() const noexcept {return rsx_indexed_second_completion_;}
    // Separate diagnostic-only prefix after the second explicit event. No
    // sixth whole PUT, third renderer operation, scanout or timing.
    bool enable_rsx_indexed_second_wait_acquire_prefix() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_indexed_second_completion_enabled_ || rsx_indexed_second_wait_acquire_prefix_enabled_)return false;
        rsx_indexed_second_wait_acquire_prefix_enabled_=true;return true;
    }
    [[nodiscard]] const auto& rsx_indexed_second_acquire() const noexcept {return rsx_indexed_second_acquire_;}
    bool enable_rsx_indexed_renderer(RsxIndexedRenderer renderer,unsigned draw_limit=1) noexcept {
        if(main_cpu_ || !renderer || (draw_limit!=1 && draw_limit!=2) || !rsx_indexed_metadata_ || !rsx_generic_xrgb_clear_model_ || !rsx_texture_metadata_ || rsx_indexed_renderer_ || rsx_point_bridge_ || headless_flip_)return false;
        rsx_indexed_renderer_=renderer;rsx_indexed_draw_limit_=draw_limit;rsx_indexed_bridge_stats_.emplace();return true;
    }
    bool enable_rsx_xrgb_backend_label_model(std::uint32_t owned_index) noexcept {
        if(owned_index>=256 || owned_index==1 || !enable_rsx_xrgb_preserve_storage_model())return false;
        rsx_xrgb_backend_label_model_.emplace(RsxXrgbBackendLabelModel{owned_index,{}});return true;
    }
    // One-shot diagnostic only. Reserve RGB storage before enabling
    // any nested resource profile; no guest-completion or physical present.
    bool enable_rsx_xrgb_headless_readback(std::uint32_t owned_index) {
        RsxXrgbHeadlessReadback capture;
        try{capture.reserved_pixels.resize(RsxXrgbHeadlessReadback::max_rgb_bytes);}
        catch(const std::bad_alloc&){return false;}
        if(!enable_rsx_xrgb_backend_label_model(owned_index))return false;
        rsx_xrgb_headless_readback_.emplace(std::move(capture));return true;
    }
    // Explicit reference-model enqueue, only after the single accepted
    // and captured XRGB frame. This cannot complete or consume the wait.
    [[nodiscard]] bool enable_gcm_xrgb_wait_flip_enqueue() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_xrgb_headless_readback_ || gcm_xrgb_wait_flip_enqueue_enabled_)return false;
        gcm_xrgb_wait_flip_enqueue_enabled_=true;return true;
    }
    [[nodiscard]] const auto& gcm_xrgb_wait_flip_ea() const noexcept {return gcm_xrgb_wait_flip_ea_;}
    [[nodiscard]] bool enable_rsx_xrgb_poll_sleep() noexcept {
        if(main_cpu_ || thread_pair_ || !gcm_xrgb_wait_flip_enqueue_enabled_ || rsx_xrgb_poll_sleep_)return false;
        rsx_xrgb_poll_sleep_.emplace();return true;
    }
    [[nodiscard]] const auto& rsx_xrgb_poll_sleep() const noexcept {return rsx_xrgb_poll_sleep_;}
    [[nodiscard]] bool enable_rsx_xrgb_completion_model() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_xrgb_poll_sleep_ || rsx_xrgb_completion_model_)return false;
        rsx_xrgb_completion_model_.emplace();return true;
    }
    [[nodiscard]] bool schedule_rsx_xrgb_completion(Ppu&, Memory&, std::uint32_t buffer_id,
        std::uint32_t flip_io,std::uint64_t due) noexcept;
    [[nodiscard]] bool deliver_rsx_xrgb_completion(Ppu&, Memory&) noexcept;
    [[nodiscard]] const auto& rsx_xrgb_completion_model() const noexcept {return rsx_xrgb_completion_model_;}
    [[nodiscard]] bool enable_rsx_xrgb_logical_timestamp_reads() noexcept {
        if(main_cpu_ || thread_pair_ || !rsx_xrgb_completion_model_ || rsx_xrgb_logical_timestamp_reads_)return false;
        rsx_xrgb_logical_timestamp_reads_.emplace();return true;
    }
    [[nodiscard]] const auto& rsx_xrgb_logical_timestamp_reads() const noexcept {return rsx_xrgb_logical_timestamp_reads_;}
    [[nodiscard]] bool enable_rsx_xrgb_sequential_frames() {
        if(main_cpu_ || thread_pair_ || !rsx_xrgb_logical_timestamp_reads_ || rsx_xrgb_sequential_frames_ || rsx_xrgb_repeatable_frames_)return false;
        RsxXrgbSequentialFrames model;
        try{model.second.reserved_pixels.resize(RsxXrgbHeadlessReadback::max_rgb_bytes);}
        catch(const std::bad_alloc&){return false;}
        rsx_xrgb_sequential_frames_.emplace(std::move(model));return true;
    }
    [[nodiscard]] const auto& rsx_xrgb_sequential_frames() const noexcept {return rsx_xrgb_sequential_frames_;}
    [[nodiscard]] bool enable_rsx_xrgb_repeatable_frames(unsigned limit) {
        if(main_cpu_ || thread_pair_ || !rsx_xrgb_logical_timestamp_reads_ || rsx_xrgb_sequential_frames_ ||
           rsx_xrgb_repeatable_frames_ || limit<2 || limit>RsxXrgbRepeatableFrames::max_frames)return false;
        RsxXrgbRepeatableFrames model;model.limit=limit;
        try{for(unsigned i=0;i<limit-1;++i)model.additional[i].reserved_pixels.resize(RsxXrgbHeadlessReadback::max_rgb_bytes);}
        catch(const std::bad_alloc&){return false;}
        rsx_xrgb_repeatable_frames_.emplace(std::move(model));return true;
    }
    [[nodiscard]] const auto& rsx_xrgb_repeatable_frames() const noexcept {return rsx_xrgb_repeatable_frames_;}
    [[nodiscard]] const RsxXrgbHeadlessReadback* current_xrgb_readback() const noexcept {return active_xrgb_readback();}





    [[nodiscard]] bool latch_rsx_xrgb_readback(Memory&) noexcept;
    [[nodiscard]] const auto& rsx_xrgb_headless_readback() const noexcept {return rsx_xrgb_headless_readback_;}
    bool enable_rsx_primitive_state() noexcept {
        if(!enable_rsx_clear_state())return false;
        rsx_primitive_state_.emplace();return true;
    }
    // A renderer is only provided explicitly by an owned host test or
    // approved adapter before the first guest instruction. CLI is null.
    bool enable_rsx_point_bridge(RsxPointRenderer renderer=nullptr) noexcept {
        if(!enable_rsx_primitive_state())return false;
        owned_triangle_bridge_=false;owned_texture_bridge_=false;rsx_point_bridge_.emplace();point_renderer_=renderer;return true;
    }
    // Explicit small owned triangle-list profile, independent of the pinned
    // original draw-prefix descriptors. No flip or implicit CLI renderer.
    bool enable_owned_triangle_bridge(RsxPointRenderer renderer) noexcept {
        if(!renderer || !enable_rsx_point_bridge(renderer))return false;
        owned_triangle_bridge_=true;return true;
    }
    // Owned uncompressed unit-zero texture path; complete register sequence
    // and source backing required in each whole transaction.
    bool enable_owned_texture_bridge(RsxPointRenderer renderer) noexcept {
        if(!enable_owned_triangle_bridge(renderer))return false;
        owned_texture_bridge_=true;return true;
    }
    // Separate owned headless profile, never installed by CLI. A host
    // latch is a real pixel copy, not a timer, IRQ, present or physical sync.
    bool enable_headless_point_flip(RsxPointRenderer renderer) noexcept {
        if(!renderer || !enable_rsx_point_bridge(renderer))return false;
        headless_flip_.emplace();return true;
    }
    [[nodiscard]] bool latch_headless_flip(Memory&) noexcept;
    [[nodiscard]] const auto& headless_flip() const noexcept {return headless_flip_;}
    // Separate profile for independently validated original-sized POINTS,
    // stippled LINES, optional wide LINE_STRIP, smooth LINE_LOOP, TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN, QUAD_STRIP, QUADS and BACK FILL POLYGON. No headless flip.
    bool enable_rsx_draw_prefix(RsxPointRenderer points,RsxPointRenderer lines,RsxPointRenderer strip=nullptr,RsxPointRenderer loop=nullptr,RsxPointRenderer triangles=nullptr,RsxPointRenderer triangle_strip=nullptr,RsxPointRenderer triangle_fan=nullptr,RsxPointRenderer quad_strip=nullptr,RsxPointRenderer quads=nullptr,RsxPointRenderer polygon_fill=nullptr) noexcept {
        if(!points || !lines || (loop && !strip) || (triangles && !loop) || (triangle_strip && !triangles) || (triangle_fan && !triangle_strip) || (quad_strip && !triangle_fan) || (quads && !quad_strip) || (polygon_fill && !quads) || !enable_rsx_point_bridge(points))return false;
        prefix_line_renderer_=lines;prefix_strip_renderer_=strip;prefix_loop_renderer_=loop;prefix_triangles_renderer_=triangles;prefix_triangle_strip_renderer_=triangle_strip;prefix_triangle_fan_renderer_=triangle_fan;prefix_quad_strip_renderer_=quad_strip;prefix_quads_renderer_=quads;prefix_polygon_fill_renderer_=polygon_fill;rsx_draw_prefix_.emplace();return true;
    }
    // Explicit, separate host-only diagnostic API. Exact-only mode cannot
    // reach the smooth draw. Require all ten preceding callbacks and the
    // experimental one; optional subsequent reference callbacks are ordered.
    // No implicit fallback, CLI flag, or headless-flip installation.
    bool enable_rsx_experimental_smooth_prefix(const std::array<RsxPointRenderer,10>& exact,
                                               RsxExperimentalPolygonCallbacks experimental) noexcept {
        for(const auto callback:exact)if(!callback)return false;
        if(!experimental.smooth || (experimental.line && !experimental.points) ||
           (experimental.stipple && !experimental.line))return false;
        if(!enable_rsx_draw_prefix(exact[0],exact[1],exact[2],exact[3],exact[4],exact[5],exact[6],exact[7],exact[8],exact[9]))return false;
        experimental_polygon_callbacks_=experimental;
        rsx_draw_prefix_->reference_mode=RsxPrefixMode::experimental_ideal_smooth;
        return true;
    }
    // Explicit one-shot diagnostic, not an upgrade of a running process.
    // Reserve all snapshot storage before installing the opt-in profile.
    bool enable_rsx_experimental_headless_prefix(const std::array<RsxPointRenderer,10>& exact,
                                                 RsxExperimentalPolygonCallbacks experimental) {
        if(!experimental.smooth || !experimental.points || !experimental.line || !experimental.stipple)return false;
        RsxExperimentalHeadlessFlipState flip;
        try{flip.reserved_pixels.resize(RsxExperimentalHeadlessFlipState::bytes);}
        catch(const std::bad_alloc&){return false;}
        if(!enable_rsx_experimental_smooth_prefix(exact,experimental))return false;
        experimental_prefix_flip_.emplace(std::move(flip));return true;
    }
    // Separate bounded two-frame opt-in, retaining the one-shot API.
    bool enable_rsx_experimental_two_frame_prefix(const std::array<RsxPointRenderer,10>& exact,
                                                   RsxExperimentalPolygonCallbacks experimental) {
        if(!experimental.smooth || !experimental.points || !experimental.line || !experimental.stipple)return false;
        RsxExperimentalHeadlessFlipState flip;
        try{flip.reserved_pixels.resize(RsxExperimentalHeadlessFlipState::bytes);
            flip.second_pixels.resize(RsxExperimentalHeadlessFlipState::bytes);}
        catch(const std::bad_alloc&){return false;}
        if(!enable_rsx_experimental_smooth_prefix(exact,experimental))return false;
        flip.two_frames=true;
        experimental_prefix_flip_.emplace(std::move(flip));return true;
    }
    [[nodiscard]] bool latch_experimental_prefix_flip(Memory&) noexcept;
    [[nodiscard]] const auto& experimental_prefix_flip() const noexcept {return experimental_prefix_flip_;}
    [[nodiscard]] const auto& rsx_draw_prefix() const noexcept {return rsx_draw_prefix_;}
    [[nodiscard]] const auto& rsx_point_bridge() const noexcept {return rsx_point_bridge_;}
    [[nodiscard]] const auto& rsx_primitive_state() const noexcept {return rsx_primitive_state_;}
    [[nodiscard]] const auto& rsx_clear_state() const noexcept {return rsx_clear_state_;}
    [[nodiscard]] const auto& rsx_surface_state() const noexcept {return rsx_surface_state_;}
    [[nodiscard]] const auto& rsx_xrgb_clear_witness() const noexcept {return rsx_xrgb_clear_witness_;}
    [[nodiscard]] const auto& rsx_local_report_model() const noexcept {return rsx_local_report_model_;}
    [[nodiscard]] const auto& rsx_xrgb_preserve_storage_model() const noexcept {return rsx_xrgb_preserve_storage_model_;}
    [[nodiscard]] const auto& rsx_xrgb_backend_label_model() const noexcept {return rsx_xrgb_backend_label_model_;}
    [[nodiscard]] const auto& rsx_idle_barrier_model() const noexcept {return rsx_idle_barrier_model_;}
    [[nodiscard]] const auto& rsx_fragment_binding() const noexcept {return rsx_fragment_binding_;}
    [[nodiscard]] const auto& rsx_indexed_metadata() const noexcept {return rsx_indexed_metadata_;}
    [[nodiscard]] const auto& rsx_font_bridge_stats() const noexcept {return rsx_font_bridge_stats_;}
    [[nodiscard]] const auto& rsx_indexed_backend_label_model() const noexcept {return rsx_indexed_backend_label_model_;}
    [[nodiscard]] const auto& rsx_indexed_pending_flip() const noexcept {return rsx_indexed_pending_flip_;}
    [[nodiscard]] const auto& rsx_indexed_bridge_stats() const noexcept {return rsx_indexed_bridge_stats_;}
    [[nodiscard]] const auto& rsx_vertex_arrays() const noexcept {return rsx_vertex_arrays_;}
    [[nodiscard]] const auto& rsx_shader_parameters() const noexcept {return rsx_shader_parameters_;}
    [[nodiscard]] const auto& rsx_transform_state() const noexcept {return rsx_transform_state_;}
    [[nodiscard]] const auto& rsx_raster_state() const noexcept {return rsx_raster_state_;}
    [[nodiscard]] const auto& rsx_texture_metadata() const noexcept {return rsx_texture_metadata_;}
    [[nodiscard]] const auto& rsx_inline_literal_model() const noexcept {return rsx_inline_literal_model_;}
    [[nodiscard]] const auto& rsx_generic_xrgb_clear_model() const noexcept {return rsx_generic_xrgb_clear_model_;}
    [[nodiscard]] const auto& rsx_state_reject() const noexcept {return rsx_state_reject_;}
    [[nodiscard]] const auto& flip_append() const noexcept {return flip_append_;}
    [[nodiscard]] const auto& flip_waiting() const noexcept {return flip_waiting_;}
    [[nodiscard]] const auto& sysutil_pending() const noexcept {return sysutil_pending_;}
    [[nodiscard]] const auto& sysutil_registry() const noexcept {return sysutil_registry_;}
    [[nodiscard]] const auto& display_setup() const noexcept {return display_setup_;}
    [[nodiscard]] const auto& virtual_video() const noexcept {return virtual_video_;}
    [[nodiscard]] const auto& gcm_flip_handler() const noexcept {return gcm_flip_handler_;}
    [[nodiscard]] const auto& gcm_graphics_handler() const noexcept {return gcm_graphics_handler_;}
    [[nodiscard]] const auto& static1_live_fifo_observation() const noexcept {return static1_live_fifo_observation_;}
    [[nodiscard]] const auto& static1_metadata_prefix() const noexcept {return static1_metadata_prefix_;}
    [[nodiscard]] const auto& gcm_tile_info() const noexcept {return gcm_tile_info_;}
    [[nodiscard]] const auto& gcm_debug_output() const noexcept {return gcm_debug_output_;}
    [[nodiscard]] const auto& gcm_first_segment() const noexcept {return gcm_first_segment_;}
    [[nodiscard]] bool gcm_callback_blocked() const noexcept {return gcm_callback_blocked_;}
    [[nodiscard]] const RsxMappedFifoStats& rsx_fifo_stats() const noexcept {return rsx_fifo_stats_;}
    [[nodiscard]] const RamOutput* ram_output() const {return ram_output_.get();}
    [[nodiscard]] const auto& gcm_init_probe() const noexcept { return gcm_probe_; }
    [[nodiscard]] PrxImports& imports() noexcept { return imports_; }
    [[nodiscard]] const auto& exitspawn_descriptors() const noexcept { return exitspawn_descriptors_; }
    [[nodiscard]] std::uint64_t import_calls() const noexcept { return import_calls_; }
    [[nodiscard]] std::span<const LwMutexQueue> lwmutex_queues() const noexcept {
        return {mutexes_.data(),mutex_count_};
    }
    [[nodiscard]] std::span<const TtyByte> tty() const noexcept {
        return {tty_large_capture_?tty_large_capture_.get():tty_capture_.data(),tty_size_};
    }
    [[nodiscard]] std::uint64_t clock_us() const noexcept { return clock_us_; }
    [[nodiscard]] std::optional<std::uint64_t> wake_us() const noexcept {
        return blocked_ ? std::optional{wake_us_} : std::nullopt;
    }
    // Virtual time is supplied by the harness. No use of the host's clock or sleep.
    [[nodiscard]] bool advance_to(std::uint64_t t) noexcept {
        if ((rsx_xrgb_completion_model_ && rsx_xrgb_completion_model_->pending && t>rsx_xrgb_completion_model_->pending->due) || t < clock_us_ || ((thread_pair_ && thread_pair_->event_queues) && t!=clock_us_) ||
            (rsx_context_ && t!=clock_us_ && !((experimental_flip_sleep_pc_ || (rsx_xrgb_poll_sleep_ && rsx_xrgb_poll_sleep_->pending_pc)) && blocked_ && t<=wake_us_))) return false;
        clock_us_ = t;
        return true;
    }
    [[nodiscard]] Lv2Result run(Ppu& ppu, Memory& memory, std::uint64_t budget);
};
} // namespace cellseed

