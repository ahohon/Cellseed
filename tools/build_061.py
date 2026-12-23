"""Build a standalone Cellseed CLI and optionally run native tests (Python 3.9+)."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
# Release QA is explicit and independent of the full developer test discovery.
QA_CORE_TESTS = ("ram_output_tests", "rsx_resources_tests", "rsx_idle_context_tests", "spu_mul_ops", "spu_single_ops", "ppu_integer_tests", "ppu_fp_vmx_tests", "ppu_vmx_025_tests", "spu_fused_ops", "rsx_mapped_fifo_tests", "ppu_fpu_027_tests", "spu_convert_ops", "virtual_video_tests", "ppu_sqrt_030_tests", "ppu_vmx_madd_031_tests", "lv2_large_tty_tests", "sysutil_pending_tests", "flip_append_tests", "ppu_vmx_fp_032_tests", "raster_state_tests", "ppu_vmx_est_033_tests", "transform_state_tests", "shader_parameters_tests", "ppu_vmx_format_036_tests", "vertex_arrays_tests", "lv2_event_flags_tests", "ppu_vmx_fused_038_tests", "fragment_binding_tests", "surface_state_tests", "clear_state_tests", "primitive_state_tests", "lv2_event_immediate_tests", "ppu_vmx_layout_042_tests", "lv2_event_timed_tests", "point_bridge_tests", "ppu_vmx_cmp_043_tests", "lv2_event_cancel_tests", "ppu_vmx_align_044_tests", "spu_controls_045_tests", "ppu_worker_memory_tests", "lv2_thread_pair_tests", "spu_elf_tests", "spu_longjmp_ops", "lv2_pair_flags_tests", "spu_halfword_link_047", "lv2_pair_mutex_tests", "spu_dfm_048_driver", "spu_inbound_mailbox_049", "spu_frds_049_driver", "lv2_nested_thread_tests", "lv2_sibling_thread_tests", "spu_outbound_mailbox_050", "lv2_third_sibling_tests", "spu_dsync_051", "lv2_fourth_sibling_tests", "spu_fesd_052_driver", "spu_interrupt_mailbox_052", "lv2_fifth_sibling_tests", "ppu_stwx_055", "spu_printf_event_053", "lv2_thread_exit_wrap_tests", "lv2_zombie_master_tests", "spu_fesd_nan_056_driver", "spu_fesd_snan_057_driver", "large_user_arena_tests", "gcm_debug_output_tests", "lv2_detached_reuse_tests", "lv2_detached_pair_tests", "lv2_detached_trio_tests", "spu_addx_059", "spu_addx_carry_060", "gcm_tiled_pitch_tests", "lv2_detached_quartet_tests", "spu_fesd_negative_qnan_061_driver", "spu_fesd_negative_canonical_062_driver", "gcm_tile_info_tests", "gcm_bind_tile_tests", "lv2_joinable_wave_tests", "lv2_multi_mutex_tests", "spu_fesd_negative_snan_063_driver", "gcm_depth_tile_metadata_tests", "gcm_flip_handler_tests", "lv2_semaphore_tests", "lv2_semaphore_reuse_tests", "lv2_semaphore_detached_tests", "spu_sfh_066", "spu_sfx_067", "spu_sfx_carry_068", "lv2_semaphore_detached_pair_tests", "lv2_semaphore_detached_trio_tests", "spu_mpys_070", "spu_mpyhh_071", "sparse_image_tests", "mmapper_reservation_tests", "lv2_semaphore_poster_joinable_tests", "lv2_semaphore_poster_second_tests", "spu_mpyhha_072", "spu_mpyhhu_074", "spu_mpyhhau_075", "spu_ahi_076", "spu_sfhi_078", "ppu_mcrf_tests", "rsxtimestamp_ramfs_tests", "rsxtimestamp_chmod_tests", "lv2_semaphore_detached_final_tests", "spu_orx_079", "spu_nand_080", "spu_eqv_081", "spu_andhi_082", "spu_orhi_083", "ppu_lwax_tests")
QA_RENDER_TESTS = ("owned_point_renderer_tests", "rsx_points_cpu_tests", "headless_flip_tests", "texture_reference_cpu_tests", "static_pair_cpu_reference")
QA_MENU_TESTS = ("homebrew_test", "model_test")
QA_OBSERVERS = (("gcm_first_segment_observer", "tests/optional/gcm_first_segment_observer.cpp"), ("inspect_ppu_thread_pair", "tools/inspect_ppu_thread_pair.cpp"), ("inspect_ppu_thread_tls", "tools/inspect_ppu_thread_tls.cpp"))
# (generator filename, output filename, fixed optional generator args)
QA_FIXTURES = (
    ("make_ram_output_fixture.py", "ramfs-1m.elf", ("--mode", "cap")),
    ("make_ram_output_fixture.py", "ramfs-1m-over.elf", ("--mode", "cap-over-one")),
    ("make_rsx_resources_fixture.py", "rsx-resources.elf", ()),
    ("make_rsx_resources_fixture.py", "rsx-oob.elf", ("--mode", "oob")),
    ("make_rsx_resources_fixture.py", "rsx-stale.elf", ("--mode", "stale")),
    ("make_rsx_resources_fixture.py", "rsx-double-free.elf", ("--mode", "double-free")),
    ("make_rsx_idle_context_fixture.py", "rsx-idle-context.elf", ()),
    ("make_rsx_idle_context_fixture.py", "rsx-idle-publish.elf", ("--mode", "publish")),
    ("make_rsx_idle_context_fixture.py", "rsx-idle-early-free.elf", ("--mode", "early-free")),
    ("make_rsx_idle_context_fixture.py", "rsx-idle-wait.elf", ("--mode", "wait")),
    ("make_rsx_idle_context_fixture.py", "rsx-idle-stale.elf", ("--mode", "stale")),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-fifo.elf", ()),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-hole.elf", ("--mode", "hole")),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-alias.elf", ("--mode", "alias")),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-bad-batch.elf", ("--mode", "bad-batch")),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-pinned.elf", ("--mode", "pinned")),
    ("make_rsx_mapped_fifo_fixture.py", "rsx-mapped-unmapped.elf", ("--mode", "unmapped")),
    ("make_gcm_first_segment_fixture.py", "gcm-first.elf", ()),
    ("make_gcm_first_segment_fixture.py", "gcm-first-preinit.elf", ("--mode", "preinit")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-wrong-pages.elf", ("--mode", "wrong-pages")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-bad-size.elf", ("--mode", "bad-size")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-bad-output.elf", ("--mode", "bad-output")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-io-output.elf", ("--mode", "io-output")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-old-sdk.elf", ("--mode", "old-sdk")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-repeat.elf", ("--mode", "repeat")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-bad-config.elf", ("--mode", "bad-config")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-callback.elf", ("--mode", "callback")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-flip.elf", ("--mode", "flip")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-bad-packet.elf", ("--mode", "bad-packet")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-over-current.elf", ("--mode", "over-current")),
    ("make_gcm_first_segment_fixture.py", "gcm-first-over-segment.elf", ("--mode", "over-segment")),
    ("make_virtual_video_fixture.py", "virtual-video.elf", ()),
    ("make_display_setup_fixture.py", "display-setup.elf", ()),
    ("make_display_setup_fixture.py", "display-preinit.elf", ("--mode", "preinit")),
    ("make_display_setup_fixture.py", "display-invalid-mode.elf", ("--mode", "invalid-mode")),
    ("make_display_setup_fixture.py", "display-bad-id.elf", ("--mode", "bad-id")),
    ("make_display_setup_fixture.py", "display-zero-width.elf", ("--mode", "zero-width")),
    ("make_display_setup_fixture.py", "display-zero-height.elf", ("--mode", "zero-height")),
    ("make_display_setup_fixture.py", "display-small-pitch.elf", ("--mode", "small-pitch")),
    ("make_display_setup_fixture.py", "display-unaligned-pitch.elf", ("--mode", "unaligned-pitch")),
    ("make_display_setup_fixture.py", "display-unaligned-offset.elf", ("--mode", "unaligned-offset")),
    ("make_display_setup_fixture.py", "display-oob.elf", ("--mode", "oob")),
    ("make_display_setup_fixture.py", "display-overflow.elf", ("--mode", "overflow")),
    ("make_display_setup_fixture.py", "display-bad-dims.elf", ("--mode", "bad-dims")),
    ("make_display_setup_fixture.py", "display-flip.elf", ("--mode", "flip")),
    ("make_sysutil_registry_fixture.py", "sysutil-registry.elf", ()),
    ("make_sysutil_registry_fixture.py", "sysutil-invalid-slot.elf", ("--mode", "invalid-slot")),
    ("make_sysutil_registry_fixture.py", "sysutil-null.elf", ("--mode", "null")),
    ("make_sysutil_registry_fixture.py", "sysutil-bad-pointer.elf", ("--mode", "bad-pointer")),
    ("make_sysutil_registry_fixture.py", "sysutil-unaligned.elf", ("--mode", "unaligned")),
    ("make_sysutil_registry_fixture.py", "sysutil-bad-entry.elf", ("--mode", "bad-entry")),
    ("make_sysutil_registry_fixture.py", "sysutil-bad-toc.elf", ("--mode", "bad-toc")),
    ("make_sysutil_registry_fixture.py", "sysutil-check.elf", ("--mode", "check")),
    ("make_large_tty_fixture.py", "large-tty.elf", ()),
    ("make_large_tty_fixture.py", "large-tty-over.elf", ("--mode", "over-one")),
    ("make_tty_fixture.py", "legacy-tty-cap.elf", ("--program", "cap")),
    ("make_sysutil_poll_fixture.py", "sysutil-poll.elf", ()),
    ("make_flip_waiting_fixture.py", "flip-waiting.elf", ()),
    ("make_flip_waiting_fixture.py", "flip-waiting-preinit.elf", ("--mode", "preinit")),
    ("make_flip_waiting_fixture.py", "flip-waiting-unknown.elf", ("--mode", "unknown")),
    ("make_flip_waiting_fixture.py", "flip-waiting-flip.elf", ("--mode", "flip")),
    ("make_flip_append_fixture.py", "flip-append.elf", ()),
    ("make_flip_append_fixture.py", "flip-append-preinit.elf", ("--mode", "preinit")),
    ("make_flip_append_fixture.py", "flip-append-no-reset.elf", ("--mode", "no-reset")),
    ("make_flip_append_fixture.py", "flip-append-no-buffer.elf", ("--mode", "no-buffer")),
    ("make_flip_append_fixture.py", "flip-append-wrong-context.elf", ("--mode", "wrong-context")),
    ("make_flip_append_fixture.py", "flip-append-invalid-id.elf", ("--mode", "invalid-id")),
    ("make_flip_append_fixture.py", "flip-append-near-end.elf", ("--mode", "near-end")),
    ("make_flip_append_fixture.py", "flip-append-publish.elf", ("--mode", "publish")),
    ("make_raster_state_fixture.py", "raster-state.elf", ()),
    ("make_raster_state_fixture.py", "raster-draw.elf", ("--mode", "draw")),
    ("make_raster_state_fixture.py", "raster-flip.elf", ("--mode", "flip")),
    ("make_raster_state_fixture.py", "raster-bad-mask.elf", ("--mode", "bad-mask")),
    ("make_raster_state_fixture.py", "raster-bad-mrt.elf", ("--mode", "bad-mrt")),
    ("make_raster_state_fixture.py", "raster-bad-viewport.elf", ("--mode", "bad-viewport")),
    ("make_raster_state_fixture.py", "raster-nan.elf", ("--mode", "nan")),
    ("make_raster_state_fixture.py", "raster-bad-depth.elf", ("--mode", "bad-depth")),
    ("make_raster_state_fixture.py", "raster-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_raster_state_fixture.py", "raster-truncated.elf", ("--mode", "truncated")),
    ("make_raster_state_fixture.py", "raster-mixed-range.elf", ("--mode", "mixed-range")),
    ("make_transform_state_fixture.py", "transform-state.elf", ()),
    ("make_transform_state_fixture.py", "transform-draw.elf", ("--mode", "draw")),
    ("make_transform_state_fixture.py", "transform-flip.elf", ("--mode", "flip")),
    ("make_transform_state_fixture.py", "transform-bad-load.elf", ("--mode", "bad-load")),
    ("make_transform_state_fixture.py", "transform-bad-start.elf", ("--mode", "bad-start")),
    ("make_transform_state_fixture.py", "transform-overflow.elf", ("--mode", "overflow")),
    ("make_transform_state_fixture.py", "transform-partial.elf", ("--mode", "partial")),
    ("make_transform_state_fixture.py", "transform-over-method-range.elf", ("--mode", "over-method-range")),
    ("make_transform_state_fixture.py", "transform-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_transform_state_fixture.py", "transform-truncated.elf", ("--mode", "truncated")),
    ("make_transform_state_fixture.py", "transform-mixed-range.elf", ("--mode", "mixed-range")),
    ("make_transform_state_fixture.py", "transform-missing-load.elf", ("--mode", "missing-load")),
    ("make_shader_parameters_fixture.py", "shader-parameters.elf", ()),
    ("make_shader_parameters_fixture.py", "shader-draw.elf", ("--mode", "draw")),
    ("make_shader_parameters_fixture.py", "shader-flip.elf", ("--mode", "flip")),
    ("make_shader_parameters_fixture.py", "shader-bad-input.elf", ("--mode", "bad-input")),
    ("make_shader_parameters_fixture.py", "shader-bad-output.elf", ("--mode", "bad-output")),
    ("make_shader_parameters_fixture.py", "shader-bad-timeout.elf", ("--mode", "bad-timeout")),
    ("make_shader_parameters_fixture.py", "shader-bad-load.elf", ("--mode", "bad-load")),
    ("make_shader_parameters_fixture.py", "shader-overflow.elf", ("--mode", "overflow")),
    ("make_shader_parameters_fixture.py", "shader-partial.elf", ("--mode", "partial")),
    ("make_shader_parameters_fixture.py", "shader-over-method-range.elf", ("--mode", "over-method-range")),
    ("make_shader_parameters_fixture.py", "shader-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_shader_parameters_fixture.py", "shader-truncated.elf", ("--mode", "truncated")),
    ("make_shader_parameters_fixture.py", "shader-missing-load.elf", ("--mode", "missing-load")),
    ("make_vertex_arrays_fixture.py", "vertex-arrays.elf", ()),
    ("make_vertex_arrays_fixture.py", "vertex-draw.elf", ("--mode", "draw")),
    ("make_vertex_arrays_fixture.py", "vertex-flip.elf", ("--mode", "flip")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-type.elf", ("--mode", "bad-type")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-count.elf", ("--mode", "bad-count")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-stride.elf", ("--mode", "bad-stride")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-alignment.elf", ("--mode", "bad-alignment")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-frequency.elf", ("--mode", "bad-frequency")),
    ("make_vertex_arrays_fixture.py", "vertex-bad-index-span.elf", ("--mode", "bad-index-span")),
    ("make_vertex_arrays_fixture.py", "vertex-main-memory.elf", ("--mode", "main-memory")),
    ("make_vertex_arrays_fixture.py", "vertex-offset-oob.elf", ("--mode", "offset-oob")),
    ("make_vertex_arrays_fixture.py", "vertex-rebind-oob.elf", ("--mode", "rebind-oob")),
    ("make_vertex_arrays_fixture.py", "vertex-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_vertex_arrays_fixture.py", "vertex-truncated.elf", ("--mode", "truncated")),
    ("make_vertex_arrays_fixture.py", "vertex-missing-format.elf", ("--mode", "missing-format")),
    ("make_event_flags_fixture.py", "event-flags-normal.elf", ("--mode", "normal")),
    ("make_event_flags_fixture.py", "event-flags-bad-create.elf", ("--mode", "bad-create")),
    ("make_event_flags_fixture.py", "event-flags-wait.elf", ("--mode", "wait")),
    ("make_event_flags_fixture.py", "event-flags-shared.elf", ("--mode", "shared")),
    ("make_fragment_binding_fixture.py", "fragment-binding.elf", ()),
    ("make_fragment_binding_fixture.py", "fragment-draw.elf", ("--mode", "draw")),
    ("make_fragment_binding_fixture.py", "fragment-flip.elf", ("--mode", "flip")),
    ("make_fragment_binding_fixture.py", "fragment-bad-location.elf", ("--mode", "bad-location")),
    ("make_fragment_binding_fixture.py", "fragment-main-memory.elf", ("--mode", "main-memory")),
    ("make_fragment_binding_fixture.py", "fragment-bad-align.elf", ("--mode", "bad-align")),
    ("make_fragment_binding_fixture.py", "fragment-bad-high.elf", ("--mode", "bad-high")),
    ("make_fragment_binding_fixture.py", "fragment-offset-oob.elf", ("--mode", "offset-oob")),
    ("make_fragment_binding_fixture.py", "fragment-bad-control.elf", ("--mode", "bad-control")),
    ("make_fragment_binding_fixture.py", "fragment-mixed-count.elf", ("--mode", "mixed-count")),
    ("make_fragment_binding_fixture.py", "fragment-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_fragment_binding_fixture.py", "fragment-truncated.elf", ("--mode", "truncated")),
    ("make_fragment_binding_fixture.py", "fragment-missing-address.elf", ("--mode", "missing-address")),
    ("make_surface_state_fixture.py", "surface-state.elf", ()),
    ("make_surface_state_fixture.py", "surface-clear.elf", ("--mode", "clear")),
    ("make_surface_state_fixture.py", "surface-draw.elf", ("--mode", "draw")),
    ("make_surface_state_fixture.py", "surface-flip.elf", ("--mode", "flip")),
    ("make_surface_state_fixture.py", "surface-bad-dma.elf", ("--mode", "bad-dma")),
    ("make_surface_state_fixture.py", "surface-bad-format.elf", ("--mode", "bad-format")),
    ("make_surface_state_fixture.py", "surface-bad-target.elf", ("--mode", "bad-target")),
    ("make_surface_state_fixture.py", "surface-pitch-small.elf", ("--mode", "pitch-small")),
    ("make_surface_state_fixture.py", "surface-pitch-align.elf", ("--mode", "pitch-align")),
    ("make_surface_state_fixture.py", "surface-offset-oob.elf", ("--mode", "offset-oob")),
    ("make_surface_state_fixture.py", "surface-offset-align.elf", ("--mode", "offset-align")),
    ("make_surface_state_fixture.py", "surface-overlap.elf", ("--mode", "overlap")),
    ("make_surface_state_fixture.py", "surface-bad-log.elf", ("--mode", "bad-log")),
    ("make_surface_state_fixture.py", "surface-bad-clip.elf", ("--mode", "bad-clip")),
    ("make_surface_state_fixture.py", "surface-bad-origin.elf", ("--mode", "bad-origin")),
    ("make_surface_state_fixture.py", "surface-inactive-pitch.elf", ("--mode", "inactive-pitch")),
    ("make_surface_state_fixture.py", "surface-bad-window.elf", ("--mode", "bad-window")),
    ("make_surface_state_fixture.py", "surface-bad-shader-window.elf", ("--mode", "bad-shader-window")),
    ("make_surface_state_fixture.py", "surface-missing-descriptor.elf", ("--mode", "missing-descriptor")),
    ("make_surface_state_fixture.py", "surface-dma-only.elf", ("--mode", "dma-only")),
    ("make_clear_state_fixture.py", "clear-state.elf", ()),
    ("make_clear_state_fixture.py", "clear-draw.elf", ("--mode", "draw")),
    ("make_clear_state_fixture.py", "clear-flip.elf", ("--mode", "flip")),
    ("make_clear_state_fixture.py", "clear-bad-mask.elf", ("--mode", "bad-mask")),
    ("make_clear_state_fixture.py", "clear-partial-color-write.elf", ("--mode", "partial-color-write")),
    ("make_clear_state_fixture.py", "clear-depth-mask-zero.elf", ("--mode", "depth-mask-zero")),
    ("make_clear_state_fixture.py", "clear-bad-scissor.elf", ("--mode", "bad-scissor")),
    ("make_clear_state_fixture.py", "clear-plan-limit.elf", ("--mode", "plan-limit")),
    ("make_clear_state_fixture.py", "clear-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_clear_state_fixture.py", "clear-truncated.elf", ("--mode", "truncated")),
    ("make_clear_state_fixture.py", "clear-rollback-first.elf", ("--mode", "rollback-first")),
    ("make_clear_state_fixture.py", "clear-no-color.elf", ("--mode", "no-color")),
    ("make_clear_state_fixture.py", "clear-no-surface.elf", ("--mode", "no-surface")),
    ("make_primitive_state_fixture.py", "primitive-state.elf", ()),
    ("make_primitive_state_fixture.py", "primitive-begin.elf", ("--mode", "begin")),
    ("make_primitive_state_fixture.py", "primitive-draw.elf", ("--mode", "draw")),
    ("make_primitive_state_fixture.py", "primitive-flip.elf", ("--mode", "flip")),
    ("make_primitive_state_fixture.py", "primitive-bad-point.elf", ("--mode", "bad-point")),
    ("make_primitive_state_fixture.py", "primitive-bad-width.elf", ("--mode", "bad-width")),
    ("make_primitive_state_fixture.py", "primitive-bad-bool.elf", ("--mode", "bad-bool")),
    ("make_primitive_state_fixture.py", "primitive-bad-factor.elf", ("--mode", "bad-factor")),
    ("make_primitive_state_fixture.py", "primitive-bad-mode.elf", ("--mode", "bad-mode")),
    ("make_primitive_state_fixture.py", "primitive-short-pattern.elf", ("--mode", "short-pattern")),
    ("make_primitive_state_fixture.py", "primitive-bad-invalidate.elf", ("--mode", "bad-invalidate")),
    ("make_primitive_state_fixture.py", "primitive-bad-invalidate-count.elf", ("--mode", "bad-invalidate-count")),
    ("make_primitive_state_fixture.py", "primitive-nonincrement.elf", ("--mode", "nonincrement")),
    ("make_primitive_state_fixture.py", "primitive-truncated.elf", ("--mode", "truncated")),
    ("make_event_immediate_fixture.py", "event-immediate-immediate.elf", ("--mode", "immediate")),
    ("make_event_immediate_fixture.py", "event-immediate-blocked.elf", ("--mode", "blocked")),
    ("make_point_bridge_fixture.py", "point-normal.elf", ("--mode", "normal")),
    ("make_point_bridge_fixture.py", "point-after-flip.elf", ("--mode", "after-flip")),
    ("make_point_bridge_fixture.py", "point-after-draw.elf", ("--mode", "after-draw")),
    ("make_point_bridge_fixture.py", "point-bad-begin.elf", ("--mode", "bad-begin")),
    ("make_point_bridge_fixture.py", "point-bad-count.elf", ("--mode", "bad-count")),
    ("make_point_bridge_fixture.py", "point-bad-index-wrap.elf", ("--mode", "bad-index-wrap")),
    ("make_point_bridge_fixture.py", "point-no-end.elf", ("--mode", "no-end")),
    ("make_point_bridge_fixture.py", "point-alias.elf", ("--mode", "alias")),
    ("make_point_bridge_fixture.py", "point-bad-shader.elf", ("--mode", "bad-shader")),
    ("make_event_timed_fixture.py", "event-timed-timed.elf", ("--mode", "timed")),
    ("make_event_timed_fixture.py", "event-timed-infinite.elf", ("--mode", "infinite")),
    ("make_point_bridge_fixture.py", "point-two.elf", ("--mode", "two")),
    ("make_point_bridge_fixture.py", "point-two-bad-position.elf", ("--mode", "two-bad-position")),
    ("make_point_bridge_fixture.py", "point-two-bad-range.elf", ("--mode", "two-bad-range")),
    ("make_point_bridge_fixture.py", "point-two-flip.elf", ("--mode", "two-flip")),
    ("make_point_bridge_fixture.py", "point-two-state.elf", ("--mode", "two-state")),
    ("make_event_cancel_fixture.py", "event-cancel.elf", ()),
    ("make_point_bridge_fixture.py", "point-flip-good.elf", ("--mode", "flip-good")),
    ("make_point_bridge_fixture.py", "point-flip-wrong-id.elf", ("--mode", "flip-wrong-id")),
    ("make_point_bridge_fixture.py", "point-flip-wrong-desc.elf", ("--mode", "flip-wrong-desc")),
    ("make_point_bridge_fixture.py", "point-flip-early.elf", ("--mode", "flip-early")),
    ("make_point_bridge_fixture.py", "point-flip-unknown.elf", ("--mode", "flip-unknown")),
    ("make_point_bridge_fixture.py", "point-flip-second-fail.elf", ("--mode", "flip-second-fail")),
    ("make_point_bridge_fixture.py", "point-flip-duplicate.elf", ("--mode", "flip-duplicate")),
    ("make_point_bridge_fixture.py", "point-flip-no-reset.elf", ("--mode", "flip-no-reset")),
    ("make_ppu_thread_pair_fixture.py", "thread-pair-normal.elf", ("--mode", "normal")),
    ("make_ppu_thread_pair_fixture.py", "thread-pair-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_ppu_thread_pair_fixture.py", "thread-pair-detached.elf", ("--mode", "detached")),
    ("make_ppu_thread_pair_fixture.py", "thread-pair-worker-fault.elf", ("--mode", "worker-fault")),
    ("make_ppu_thread_tls_fixture.py", "thread-tls-normal.elf", ("--mode", "normal")),
    ("make_ppu_thread_tls_fixture.py", "thread-tls-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_ppu_thread_tls_fixture.py", "thread-tls-detached.elf", ("--mode", "detached")),
    ("make_ppu_thread_tls_fixture.py", "thread-tls-worker-fault.elf", ("--mode", "worker-fault")),
    ("make_ppu_thread_tls_fixture.py", "thread-tls-bad-tls.elf", ("--mode", "bad-tls")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-normal.elf", ("--mode", "normal")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-detached.elf", ("--mode", "detached")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-worker-fault.elf", ("--mode", "worker-fault")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-worker-unsupported.elf", ("--mode", "worker-unsupported")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-bad-tls.elf", ("--mode", "bad-tls")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-bad-tls-args.elf", ("--mode", "bad-tls-args")),
    ("make_lv2_thread_pair_fixture.py", "lv2-pair-join-bad-output.elf", ("--mode", "join-bad-output")),
    ("make_spu_legacy_note_fixture_046.py", "spu-note-plain.elf", ("--mode", "plain")),
    ("make_spu_legacy_note_fixture_046.py", "spu-note-malformed-program-note.elf", ("--mode", "malformed-program-note")),
    ("make_spu_legacy_note_fixture_046.py", "spu-note-legacy.elf", ("--mode", "legacy")),
    ("make_spu_legacy_note_fixture_046.py", "spu-note-invalid-byte.elf", ("--mode", "invalid-byte")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-wake.elf", ("--mode", "wake")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-cancel.elf", ("--mode", "cancel")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-timeout.elf", ("--mode", "timeout")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-deadlock.elf", ("--mode", "deadlock")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-single.elf", ("--mode", "single")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-dual.elf", ("--mode", "dual")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-reverse.elf", ("--mode", "reverse")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-reverse-fault.elf", ("--mode", "reverse-fault")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-bad-output.elf", ("--mode", "bad-output")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-dual-timeout.elf", ("--mode", "dual-timeout")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-dual-alias.elf", ("--mode", "dual-alias")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-cancel-alias.elf", ("--mode", "cancel-alias")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-and-clear-all.elf", ("--mode", "and-clear-all")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-immediate.elf", ("--mode", "immediate")),
    ("make_lv2_pair_flags_fixture.py", "lv2-flags-exit-reap.elf", ("--mode", "exit-reap")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-handoff.elf", ("--mode", "handoff")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-recursive.elf", ("--mode", "recursive")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-nonrecursive.elf", ("--mode", "nonrecursive")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-timeout.elf", ("--mode", "timeout")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-deadlock.elf", ("--mode", "deadlock")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-reverse.elf", ("--mode", "reverse")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-worker-held-exit.elf", ("--mode", "worker-held-exit")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-main-held-exit.elf", ("--mode", "main-held-exit")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-reap.elf", ("--mode", "reap")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-forged.elf", ("--mode", "forged")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-mixed.elf", ("--mode", "mixed")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-mixed-equal.elf", ("--mode", "mixed-equal")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-priority.elf", ("--mode", "priority")),
    ("make_lv2_pair_mutex_fixture.py", "lv2-mutex-priority-bad.elf", ("--mode", "priority-bad")),
    ("make_spu_dfm_vectors_048.py", "spu-dfm-vectors-048.txt", ()),
    ("make_spu_frds_vectors_049.py", "spu-frds-vectors-049.txt", ()),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-normal.elf", ("--mode", "normal")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-early-exit.elf", ("--mode", "early-exit")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-nested-fault.elf", ("--mode", "nested-fault")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-detached.elf", ("--mode", "detached")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-foreign-join.elf", ("--mode", "foreign-join")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-parent-early-exit.elf", ("--mode", "parent-early-exit")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-third-level.elf", ("--mode", "third-level")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-sibling.elf", ("--mode", "sibling")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-join-output.elf", ("--mode", "join-output")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-nested-foreign-join.elf", ("--mode", "nested-foreign-join")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-stack-fault.elf", ("--mode", "stack-fault")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-flag-wake.elf", ("--mode", "flag-wake")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-mutex-transfer.elf", ("--mode", "mutex-transfer")),
    ("make_lv2_nested_thread_fixture.py", "lv2-nested-flag-two-refuse.elf", ("--mode", "flag-two-refuse")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-second-first.elf", ("--mode", "second-first")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-first-first.elf", ("--mode", "first-first")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-sibling-fault.elf", ("--mode", "sibling-fault")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-bad-priority.elf", ("--mode", "bad-priority")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-detached.elf", ("--mode", "detached")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-third-sibling.elf", ("--mode", "third-sibling")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-foreign-join.elf", ("--mode", "foreign-join")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-parent-early-exit.elf", ("--mode", "parent-early-exit")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-join-other-output.elf", ("--mode", "join-other-output")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-sibling-foreign-join.elf", ("--mode", "sibling-foreign-join")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-stack-fault.elf", ("--mode", "stack-fault")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-flag-wake.elf", ("--mode", "flag-wake")),
    ("make_lv2_sibling_thread_fixture.py", "lv2-sibling-mutex-transfer.elf", ("--mode", "mutex-transfer")),
    ("make_spu_dfm_invalid_vectors_050.py", "spu-dfm-invalid-vectors-050.txt", ()),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-third-first.elf", ("--mode", "third-first")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-first-first.elf", ("--mode", "first-first")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-third-fault.elf", ("--mode", "third-fault")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-bad-priority.elf", ("--mode", "bad-priority")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-bad-descriptor.elf", ("--mode", "bad-descriptor")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-detached.elf", ("--mode", "detached")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-fourth-sibling.elf", ("--mode", "fourth-sibling")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-foreign-join.elf", ("--mode", "foreign-join")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-parent-early-exit.elf", ("--mode", "parent-early-exit")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-join-other-output.elf", ("--mode", "join-other-output")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-third-foreign-join.elf", ("--mode", "third-foreign-join")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-stack-fault.elf", ("--mode", "stack-fault")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-flag-wake.elf", ("--mode", "flag-wake")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-mutex-transfer.elf", ("--mode", "mutex-transfer")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-timer-sleep.elf", ("--mode", "timer-sleep")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-timer-zero.elf", ("--mode", "timer-zero")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-timer-limit.elf", ("--mode", "timer-limit")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-timer-order.elf", ("--mode", "timer-order")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-timer-same.elf", ("--mode", "timer-same")),
    ("make_lv2_third_sibling_fixture.py", "lv2-third-main-sleep.elf", ("--mode", "main-sleep")),
    ("make_spu_frds_canonical_vectors_051.py", "spu-frds-canonical-vectors-051.txt", ()),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-fourth-first.elf", ("--mode", "fourth-first")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-first-first.elf", ("--mode", "first-first")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-bad-priority.elf", ("--mode", "bad-priority")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-fifth-refuse.elf", ("--mode", "fifth-refuse")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-fourth-fault.elf", ("--mode", "fourth-fault")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-stack-fault.elf", ("--mode", "stack-fault")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-fifo.elf", ("--mode", "fifo")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-priority.elf", ("--mode", "priority")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-set-all.elf", ("--mode", "set-all")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-cancel-all.elf", ("--mode", "cancel-all")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-cancel-alias.elf", ("--mode", "cancel-alias")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-single.elf", ("--mode", "single")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-atomic-set.elf", ("--mode", "atomic-set")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-atomic-cancel.elf", ("--mode", "atomic-cancel")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-output-alias.elf", ("--mode", "output-alias")),
    ("make_lv2_fourth_sibling_fixture.py", "lv2-fourth-priority-main.elf", ("--mode", "priority-main")),
    ("make_spu_fesd_vectors_052.py", "spu-fesd-vectors-052.txt", ()),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-fifth-first.elf", ("--mode", "fifth-first")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-first-first.elf", ("--mode", "first-first")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-bad-priority.elf", ("--mode", "bad-priority")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-sixth-refuse.elf", ("--mode", "sixth-refuse")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-fifth-fault.elf", ("--mode", "fifth-fault")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-stack-fault.elf", ("--mode", "stack-fault")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-fifo.elf", ("--mode", "fifo")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-priority.elf", ("--mode", "priority")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-set-all.elf", ("--mode", "set-all")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-cancel-all.elf", ("--mode", "cancel-all")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-cancel-alias.elf", ("--mode", "cancel-alias")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-single.elf", ("--mode", "single")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-atomic-set.elf", ("--mode", "atomic-set")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-atomic-cancel.elf", ("--mode", "atomic-cancel")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-output-alias.elf", ("--mode", "output-alias")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-priority-main.elf", ("--mode", "priority-main")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-timeout-all.elf", ("--mode", "timeout-all")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-atomic-timeout.elf", ("--mode", "atomic-timeout")),
    ("make_lv2_fifth_sibling_fixture.py", "lv2-fifth-sleep-last.elf", ("--mode", "sleep-last")),
    ("make_static_pair_fixture_053.py", "static-pair-vp.bin", ("--mode", "vp")),
    ("make_static_pair_fixture_053.py", "static-pair-const-identity.bin", ("--mode", "const-identity")),
    ("make_static_pair_fixture_053.py", "static-pair-const-shift1.bin", ("--mode", "const-shift1")),
    ("make_static_pair_fixture_053.py", "static-pair-const-shift2.bin", ("--mode", "const-shift2")),
    ("make_static_pair_fixture_053.py", "static-pair-input-identity.bin", ("--mode", "input-identity")),
    ("make_static_pair_fixture_053.py", "static-pair-input-uv.bin", ("--mode", "input-uv")),
    ("make_static_pair_fixture_053.py", "static-pair-input-color.bin", ("--mode", "input-color")),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-all-wrapper.elf', ('--mode', 'all-wrapper')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-reverse-wrapper.elf', ('--mode', 'reverse-wrapper')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-mixed-raw.elf', ('--mode', 'mixed-raw')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-wide-value.elf', ('--mode', 'wide-value')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-bad-tp.elf', ('--mode', 'bad-tp')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-parent-early.elf', ('--mode', 'parent-early')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-main-wrapper.elf', ('--mode', 'main-wrapper')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-registration-refused.elf', ('--mode', 'registration-refused')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-private-wait.elf', ('--mode', 'private-wait')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-mutex-owner.elf', ('--mode', 'mutex-owner')),
    ('make_lv2_thread_exit_wrap_fixture.py', 'lv2-wrapper-tls-after-exit.elf', ('--mode', 'tls-after-exit')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-preserve.elf', ('--mode', 'orphan-preserve')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-join.elf', ('--mode', 'orphan-join')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-teardown.elf', ('--mode', 'orphan-teardown')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-partial.elf', ('--mode', 'orphan-partial')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-unknown.elf', ('--mode', 'orphan-unknown')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-output.elf', ('--mode', 'orphan-output')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-double.elf', ('--mode', 'orphan-double')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-orphan-before-master.elf', ('--mode', 'orphan-before-master')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-live-child.elf', ('--mode', 'live-child')),
    ('make_lv2_zombie_master_fixture.py', 'lv2-zombies-raw-child.elf', ('--mode', 'raw-child')),
    ('make_spu_fesd_nan_056_vectors.py', 'spu-fesd-nan-056-vectors.txt', ()),
    ('make_spu_fesd_snan_057_vectors.py', 'spu-fesd-snan-057-vectors.txt', ()),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-valid.elf', ('--mode', 'valid')),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-preinit.elf', ('--mode', 'preinit')),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-zero.elf', ('--mode', 'zero')),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-four.elf', ('--mode', 'four')),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-negative.elf', ('--mode', 'negative')),
    ('make_gcm_debug_output_fixture.py', 'gcm-debug-wide.elf', ('--mode', 'wide')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-fresh-reuse.elf', ('--mode', 'fresh-reuse')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-live-capacity.elf', ('--mode', 'live-capacity')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-old-master-id.elf', ('--mode', 'old-master-id')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-stale-first-id.elf', ('--mode', 'stale-first-id')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-join-detached.elf', ('--mode', 'join-detached')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-raw-detached.elf', ('--mode', 'raw-detached')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-foreign-zombie-join.elf', ('--mode', 'foreign-zombie-join')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-wrong-flags.elf', ('--mode', 'wrong-flags')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-reuse-limit.elf', ('--mode', 'reuse-limit')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-orphan-join-live.elf', ('--mode', 'orphan-join-live')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-invalid-tp.elf', ('--mode', 'invalid-tp')),
    ('make_lv2_detached_reuse_fixture.py', 'lv2-detached-reuse-child-create.elf', ('--mode', 'child-create')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-pair-exit.elf', ('--mode', 'pair-exit')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-pair-capacity.elf', ('--mode', 'pair-capacity')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-reuse-first.elf', ('--mode', 'reuse-first')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-reuse-second.elf', ('--mode', 'reuse-second')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-stale-first.elf', ('--mode', 'stale-first')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-stale-second.elf', ('--mode', 'stale-second')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-foreign-join.elf', ('--mode', 'foreign-join')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-second-invalid-tp.elf', ('--mode', 'second-invalid-tp')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-second-raw.elf', ('--mode', 'second-raw')),
    ('make_lv2_detached_pair_fixture.py', 'lv2-detached-pair-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-trio-exit.elf', ('--mode', 'trio-exit')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-trio-capacity.elf', ('--mode', 'trio-capacity')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-reuse-first.elf', ('--mode', 'reuse-first')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-reuse-second.elf', ('--mode', 'reuse-second')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-reuse-third.elf', ('--mode', 'reuse-third')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-stale-first.elf', ('--mode', 'stale-first')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-stale-second.elf', ('--mode', 'stale-second')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-stale-third.elf', ('--mode', 'stale-third')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-foreign-join-third.elf', ('--mode', 'foreign-join-third')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-third-invalid-tp.elf', ('--mode', 'third-invalid-tp')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-third-raw.elf', ('--mode', 'third-raw')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-third-flag.elf', ('--mode', 'third-flag')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-third-cancel.elf', ('--mode', 'third-cancel')),
    ('make_lv2_detached_trio_fixture.py', 'lv2-detached-trio-third-timeout.elf', ('--mode', 'third-timeout')),
    ('make_gcm_tiled_pitch_fixture.py', 'gcm-tiled-pitch-valid.elf', ('--mode', 'valid')),
    ('make_gcm_tiled_pitch_fixture.py', 'gcm-tiled-pitch-preinit.elf', ('--mode', 'preinit')),
    ('make_gcm_tiled_pitch_fixture.py', 'gcm-tiled-pitch-wide.elf', ('--mode', 'wide')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-quartet-exit.elf', ('--mode', 'quartet-exit')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-quartet-capacity.elf', ('--mode', 'quartet-capacity')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-joinable-capacity.elf', ('--mode', 'joinable-capacity')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-stale-master.elf', ('--mode', 'stale-master')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-detached-join-fourth.elf', ('--mode', 'detached-join-fourth')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-fourth-foreign-join.elf', ('--mode', 'fourth-foreign-join')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-fourth-invalid-tp.elf', ('--mode', 'fourth-invalid-tp')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-fourth-raw.elf', ('--mode', 'fourth-raw')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-pair-flag.elf', ('--mode', 'pair-flag')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-pair-cancel.elf', ('--mode', 'pair-cancel')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-pair-timeout.elf', ('--mode', 'pair-timeout')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-mutex-transfer.elf', ('--mode', 'mutex-transfer')),
    ('make_lv2_detached_quartet_fixture.py', 'lv2-detached-quartet-mutex-owner-exit.elf', ('--mode', 'mutex-owner-exit')),
    ('make_spu_fesd_negative_qnan_061_vectors.py', 'spu-fesd-negative-qnan-061-vectors.txt', ()),
    ('make_spu_fesd_negative_canonical_062_vectors.py', 'spu-fesd-negative-canonical-062-vectors.txt', ()),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-valid.elf', ('--mode', 'valid')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-preinit.elf', ('--mode', 'preinit')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide.elf', ('--mode', 'wide')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-main.elf', ('--mode', 'main')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-comp.elf', ('--mode', 'comp')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-zero-size.elf', ('--mode', 'zero-size')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-zero-pitch.elf', ('--mode', 'zero-pitch')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-unsupported-pitch.elf', ('--mode', 'unsupported-pitch')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-range.elf', ('--mode', 'range')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-location.elf', ('--mode', 'wide-location')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-offset.elf', ('--mode', 'wide-offset')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-size.elf', ('--mode', 'wide-size')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-pitch.elf', ('--mode', 'wide-pitch')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-comp.elf', ('--mode', 'wide-comp')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-base.elf', ('--mode', 'wide-base')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-wide-bank.elf', ('--mode', 'wide-bank')),
    ('make_gcm_tile_info_fixture.py', 'gcm-tile-info-overflow-range.elf', ('--mode', 'overflow-range')),
    ('make_gcm_bind_tile_fixture.py', 'gcm-bind-tile-valid.elf', ('--mode', 'valid')),
    ('make_gcm_bind_tile_fixture.py', 'gcm-bind-tile-preinit.elf', ('--mode', 'preinit')),
    ('make_gcm_bind_tile_fixture.py', 'gcm-bind-tile-wide.elf', ('--mode', 'wide')),
    ('make_gcm_bind_tile_fixture.py', 'gcm-bind-tile-unset.elf', ('--mode', 'unset')),
    ('make_gcm_bind_tile_fixture.py', 'gcm-bind-tile-unset-after.elf', ('--mode', 'unset-after')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-normal.elf', ('--mode', 'wave-normal')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-cancel.elf', ('--mode', 'wave-cancel')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-after-detached.elf', ('--mode', 'wave-after-detached')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-join-after-exit.elf', ('--mode', 'wave-join-after-exit')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-capacity.elf', ('--mode', 'wave-capacity')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-early.elf', ('--mode', 'wave-early')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-detached-refuse.elf', ('--mode', 'wave-detached-refuse')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-stale-master.elf', ('--mode', 'wave-stale-master')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-stale-detached.elf', ('--mode', 'wave-stale-detached')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-foreign.elf', ('--mode', 'wave-foreign')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-invalid-tp.elf', ('--mode', 'wave-invalid-tp')),
    ('make_lv2_joinable_wave_fixture.py', 'lv2-joinable-wave-wave-join-other-output.elf', ('--mode', 'wave-join-other-output')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-fifo.elf', ('--mode', 'fifo')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-priority.elf', ('--mode', 'priority')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-recursive.elf', ('--mode', 'recursive')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-timeout-all.elf', ('--mode', 'timeout-all')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-timeout-one.elf', ('--mode', 'timeout-one')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-atomic-unlock.elf', ('--mode', 'atomic-unlock')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-atomic-timeout.elf', ('--mode', 'atomic-timeout')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-priority-main.elf', ('--mode', 'priority-main')),
    ('make_lv2_multi_mutex_fixture.py', 'lv2-multi-mutex-alias-deadline.elf', ('--mode', 'alias-deadline')),
    ('make_spu_fesd_negative_snan_063_vectors.py', 'spu-fesd-negative-snan-063-vectors.txt', ()),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-valid.elf', ('--mode', 'valid')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-comp7.elf', ('--mode', 'comp7')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-comp8.elf', ('--mode', 'comp8')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-comp10.elf', ('--mode', 'comp10')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-comp11.elf', ('--mode', 'comp11')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-comp12.elf', ('--mode', 'comp12')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-main.elf', ('--mode', 'main')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-range.elf', ('--mode', 'range')),
    ('make_gcm_depth_tile_metadata_fixture.py', 'gcm-depth-tile-metadata-wide.elf', ('--mode', 'wide')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-valid.elf', ('--mode', 'valid')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-preinit.elf', ('--mode', 'preinit')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-unaligned.elf', ('--mode', 'unaligned')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-unmapped.elf', ('--mode', 'unmapped')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-wide.elf', ('--mode', 'wide')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-nonexec.elf', ('--mode', 'nonexec')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-entry-misaligned.elf', ('--mode', 'entry-misaligned')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-entry-trap.elf', ('--mode', 'entry-trap')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-toc-wrong.elf', ('--mode', 'toc-wrong')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-toc-unaligned.elf', ('--mode', 'toc-unaligned')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-toc-unmapped.elf', ('--mode', 'toc-unmapped')),
    ('make_gcm_flip_handler_fixture.py', 'gcm-flip-handler-toc-executable.elf', ('--mode', 'toc-executable')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-fifo.elf', ('--mode', 'fifo')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-priority.elf', ('--mode', 'priority')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-multi-post.elf', ('--mode', 'multi-post')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-timeout-all.elf', ('--mode', 'timeout-all')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-timeout-one.elf', ('--mode', 'timeout-one')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-atomic-post.elf', ('--mode', 'atomic-post')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-atomic-timeout.elf', ('--mode', 'atomic-timeout')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-priority-main.elf', ('--mode', 'priority-main')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-deadlock.elf', ('--mode', 'deadlock')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-capacity.elf', ('--mode', 'capacity')),
    ('make_lv2_semaphore_fixture.py', 'lv2-semaphore-process-reap.elf', ('--mode', 'process-reap')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-after-exit.elf', ('--mode', 'after-exit')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-stale-join.elf', ('--mode', 'stale-join')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-second-raw.elf', ('--mode', 'second-raw')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-first-raw.elf', ('--mode', 'first-raw')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-third-capacity.elf', ('--mode', 'third-capacity')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-before-join.elf', ('--mode', 'before-join')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-nested-before.elf', ('--mode', 'nested-before')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-second-invalid-tp.elf', ('--mode', 'second-invalid-tp')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-detached-refusal.elf', ('--mode', 'detached-refusal')),
    ('make_lv2_semaphore_reuse_fixture.py', 'lv2-semaphore-reuse-foreign-join.elf', ('--mode', 'foreign-join')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-overflow.elf', ('--mode', 'overflow')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-timeout.elf', ('--mode', 'timeout')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-deadlock.elf', ('--mode', 'deadlock')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-raw-exit.elf', ('--mode', 'raw-exit')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-invalid-tp.elf', ('--mode', 'invalid-tp')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-stale-join.elf', ('--mode', 'stale-join')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-detached-capacity.elf', ('--mode', 'detached-capacity')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-after-reap.elf', ('--mode', 'after-reap')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-joinable-refusal.elf', ('--mode', 'joinable-refusal')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-before-second-join.elf', ('--mode', 'before-second-join')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-stale-sequential.elf', ('--mode', 'stale-sequential')),
    ('make_lv2_semaphore_detached_fixture.py', 'lv2-semaphore-detached-both-timeout.elf', ('--mode', 'both-timeout')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-batch.elf', ('--mode', 'batch')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-overflow.elf', ('--mode', 'overflow')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-timeout.elf', ('--mode', 'timeout')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-mixed-timeout.elf', ('--mode', 'mixed-timeout')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-deadlock.elf', ('--mode', 'deadlock')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-third-capacity.elf', ('--mode', 'third-capacity')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-after-reap.elf', ('--mode', 'after-reap')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-join-second.elf', ('--mode', 'join-second')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-joinable-refusal.elf', ('--mode', 'joinable-refusal')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-first-not-waiting.elf', ('--mode', 'first-not-waiting')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-first-reaped.elf', ('--mode', 'first-reaped')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-aliased-output.elf', ('--mode', 'aliased-output')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-aliased-descriptor.elf', ('--mode', 'aliased-descriptor')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-aliased-name.elf', ('--mode', 'aliased-name')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-second-invalid-tp.elf', ('--mode', 'second-invalid-tp')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-second-raw-exit.elf', ('--mode', 'second-raw-exit')),
    ('make_lv2_semaphore_detached_pair_fixture.py', 'lv2-semaphore-detached-pair-main-timeout.elf', ('--mode', 'main-timeout')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-fifo.elf', ('--mode', 'fifo')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-batch.elf', ('--mode', 'batch')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-overflow.elf', ('--mode', 'overflow')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-deadline.elf', ('--mode', 'deadline')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-deadline-before.elf', ('--mode', 'deadline-before')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-deadlock.elf', ('--mode', 'deadlock')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-fourth-capacity.elf', ('--mode', 'fourth-capacity')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-after-reap.elf', ('--mode', 'after-reap')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-join-third.elf', ('--mode', 'join-third')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-joinable-refusal.elf', ('--mode', 'joinable-refusal')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-second-not-waiting.elf', ('--mode', 'second-not-waiting')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-first-reaped.elf', ('--mode', 'first-reaped')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-first-timed.elf', ('--mode', 'first-timed')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-second-timed.elf', ('--mode', 'second-timed')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-different-semaphore.elf', ('--mode', 'different-semaphore')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-aliased-output.elf', ('--mode', 'aliased-output')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-aliased-descriptor.elf', ('--mode', 'aliased-descriptor')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-aliased-name.elf', ('--mode', 'aliased-name')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-third-invalid-tp.elf', ('--mode', 'third-invalid-tp')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-third-raw-exit.elf', ('--mode', 'third-raw-exit')),
    ('make_lv2_semaphore_detached_trio_fixture.py', 'lv2-semaphore-detached-trio-main-timeout.elf', ('--mode', 'main-timeout')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-overflow-poster.elf', ('--mode', 'overflow-poster')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-capacity.elf', ('--mode', 'poster-capacity')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-live-capacity.elf', ('--mode', 'poster-live-capacity')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-bad-arg.elf', ('--mode', 'bad-arg')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-wrong-flags.elf', ('--mode', 'wrong-flags')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-before-third-wait.elf', ('--mode', 'before-third-wait')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-before-third-create.elf', ('--mode', 'before-third-create')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-peer-wake.elf', ('--mode', 'peer-wake')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-short-third.elf', ('--mode', 'short-third')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-elapsed-deadline.elf', ('--mode', 'elapsed-deadline')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-aliased-output.elf', ('--mode', 'aliased-output')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-aliased-descriptor.elf', ('--mode', 'aliased-descriptor')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-aliased-name.elf', ('--mode', 'aliased-name')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-raw.elf', ('--mode', 'poster-raw')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-bad-tp.elf', ('--mode', 'poster-bad-tp')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-bad-join-output.elf', ('--mode', 'poster-bad-join-output')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-wrong-join.elf', ('--mode', 'poster-wrong-join')),
    ('make_lv2_semaphore_poster_joinable_fixture.py', 'lv2-semaphore-poster-joinable-poster-deadlock.elf', ('--mode', 'poster-deadlock')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-overflow-second.elf', ('--mode', 'overflow-second')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-capacity.elf', ('--mode', 'second-capacity')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-live-capacity.elf', ('--mode', 'second-live-capacity')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-before-first-join.elf', ('--mode', 'before-first-join')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-before-first-reap.elf', ('--mode', 'before-first-reap')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-wrong-elapsed.elf', ('--mode', 'wrong-elapsed')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-too-late.elf', ('--mode', 'too-late')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-wrong-arg.elf', ('--mode', 'wrong-arg')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-wrong-flags.elf', ('--mode', 'wrong-flags')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-different-descriptor.elf', ('--mode', 'different-descriptor')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-peer-wake.elf', ('--mode', 'peer-wake')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-aliased-output.elf', ('--mode', 'aliased-output')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-aliased-descriptor.elf', ('--mode', 'aliased-descriptor')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-aliased-name.elf', ('--mode', 'aliased-name')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-raw.elf', ('--mode', 'second-raw')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-bad-tp.elf', ('--mode', 'second-bad-tp')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-bad-join-output.elf', ('--mode', 'second-bad-join-output')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-wrong-join.elf', ('--mode', 'second-wrong-join')),
    ('make_lv2_semaphore_poster_second_fixture.py', 'lv2-semaphore-poster-second-second-deadlock.elf', ('--mode', 'second-deadlock')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-overflow.elf', ('--mode', 'overflow')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-actual-boundary.elf', ('--mode', 'actual-boundary')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-capacity-live.elf', ('--mode', 'capacity-live')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-capacity-reaped.elf', ('--mode', 'capacity-reaped')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-before-second-join.elf', ('--mode', 'before-second-join')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-before-second-reap.elf', ('--mode', 'before-second-reap')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-wrong-time.elf', ('--mode', 'wrong-time')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-extra-sleep.elf', ('--mode', 'extra-sleep')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-wrong-arg.elf', ('--mode', 'wrong-arg')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-wrong-flags.elf', ('--mode', 'wrong-flags')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-bad-output.elf', ('--mode', 'bad-output')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-stale-first-join.elf', ('--mode', 'stale-first-join')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-stale-poster-join.elf', ('--mode', 'stale-poster-join')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-new-detached-join.elf', ('--mode', 'new-detached-join')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-raw-exit.elf', ('--mode', 'raw-exit')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-invalid-tp.elf', ('--mode', 'invalid-tp')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-deadlock.elf', ('--mode', 'deadlock')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-main-exit-live.elf', ('--mode', 'main-exit-live')),
    ('make_lv2_semaphore_detached_final_fixture.py', 'lv2-semaphore-detached-final-main-timeout.elf', ('--mode', 'main-timeout')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-normal.elf', ('--mode', 'normal')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-wrong-argument.elf', ('--mode', 'wrong-argument')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-wrong-descriptor.elf', ('--mode', 'wrong-descriptor')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-bad-output.elf', ('--mode', 'bad-output')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-stale-join.elf', ('--mode', 'stale-join')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-duplicate-poster.elf', ('--mode', 'duplicate-poster')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-no-waiter.elf', ('--mode', 'no-waiter')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-raw-exit.elf', ('--mode', 'raw-exit')),
    ('make_lv2_semaphore_poster_overflow_fixture.py', 'lv2-semaphore-poster-overflow-invalid-tp.elf', ('--mode', 'invalid-tp')),
)



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"))
    parser.add_argument("--build", type=Path, default=ROOT / "build-061")
    parser.add_argument("--test", action="store_true")
    parser.add_argument("--target", choices=("native", "windows-x64"), default="native",
                        help="cross-build Windows x64 with Zig; do not execute foreign binaries")
    parser.add_argument("--menu", action="store_true", help="also build the Windows menu and RSX demo")
    parser.add_argument("--qa", action="store_true", help="build focused 0.61 QA runner, binaries and synthetic fixtures")
    parser.add_argument("--run-qa", action="store_true", help="run the just-built native QA suite (requires --qa)")
    parser.add_argument("-j", type=int, default=4)
    args = parser.parse_args()
    if args.j < 1:
        parser.error("-j must be positive")
    if args.run_qa and not args.qa:
        parser.error("--run-qa requires --qa")
    build = args.build.resolve()
    zig = Path(args.cxx).stem.lower() == "zig"
    compiler = [args.cxx] + (["c++"] if zig else [])
    windows = os.name == "nt" or args.target == "windows-x64"
    cross = args.target == "windows-x64" and os.name != "nt"
    if cross and (not zig or args.test or args.run_qa):
        parser.error("Windows cross-build requires Zig and cannot run native tests")
    if args.menu and not windows:
        parser.error("--menu requires Windows")
    build.mkdir(exist_ok=True, parents=True)
    if cross:
        compiler += ["-target", "x86_64-windows-gnu"]
    suffix = ".exe" if windows else ""
    flags = ["-std=c++20", "-O2", "-UNDEBUG", "-Iinclude", "-Wall", "-Wextra"]
    link = []
    if windows:
        link = ["-lshell32", "-s"]
        if not zig:
            link.extend(["-static", "-Wl,--stack,16777216"])

    def run(*cmd):
        subprocess.run(cmd, check=True, cwd=ROOT)

    def compile_one(src):
        obj = build / (src.stem + ".o")
        run(*compiler, *flags, "-c", src, "-o", obj)
        return obj

    with ThreadPoolExecutor(args.j) as pool:
        core = list(pool.map(compile_one, sorted(s for s in (ROOT / "src").glob("*.cpp")
                                                 if s.stem not in ("main", "demo_scheduler", "rsx_point_renderer", "spu_printf_event"))))
        app = build / ("cellseed" + suffix)
        run(*compiler, *flags, "src/main.cpp", "src/demo_scheduler.cpp", *core, *link, "-o", app)
        print("Built", app, flush=True)
        if args.menu:
            if not windows:
                parser.error("--menu requires Windows")
            run(*compiler, *flags, "launcher/src/menu.cpp", "-municode", "-Wl,--subsystem,windows",
                "-luser32", "-lgdi32", "-lcomdlg32", *link, "-o", build / "CellseedMenu.exe")
            run(*compiler, *flags, "-Irsx-draw-seed/include", "-Irsxseed/include",
                "-Iraster-seed/include", "rsx-draw-seed/src/main.cpp", "rsx-draw-seed/src/draw.cpp",
                "rsxseed/src/fifo.cpp", "raster-seed/src/raster.cpp", *link, "-o", build / "rsx-draw.exe")
            with tempfile.TemporaryDirectory() as tmp:
                captures = [Path(tmp) / ("synthetic-" + name + ".bin") for name in ("fifo", "positions")]
                run(sys.executable, "-B", "rsx-draw-seed/examples/make_fixture.py", *captures)
                for f in captures:
                    shutil.copyfile(f, build / f.name)
        # Only the explicitly owned software-renderer/headless tests link this adapter.
        # The default CLI and the refusal/spy bridge test must stay adapter-free.
        adapter = []
        if args.qa or args.test:
            for source, output in (("src/rsx_point_renderer.cpp", "private-point-renderer.o"),
                                   ("vp-mov-reference/vp.cpp", "private-point-vp.o")):
                obj = build / output
                run(*compiler, *flags, "-c", source, "-o", obj)
                adapter.append(obj)

        # The explicit SPU printf event service is never linked into the ordinary CLI.
        event_service = []
        if args.qa or args.test:
            obj = build / "private-spu-printf-event.o"
            run(*compiler, *flags, "-c", "src/spu_printf_event.cpp", "-o", obj)
            event_service.append(obj)

        def link_owned_renderer(directory):
            owned = directory / ("owned_point_renderer_tests" + suffix)
            run(*compiler, *flags, "-DCELLSEED_TEST_POINT_RENDERER", "tests/point_bridge_tests.cpp",
                *core, *adapter, *link, "-o", owned)
            return owned

        if args.qa:
            qa = build / "qa"
            qa.mkdir(exist_ok=True)
            def link_qa_core(name):
                extra = event_service if name == "spu_printf_event_053" else []
                run(*compiler, *flags, f"tests/{name}.cpp", *core, *extra, *link, "-o", qa / (name + suffix))
            list(pool.map(link_qa_core, QA_CORE_TESTS))
            link_owned_renderer(qa)
            run(*compiler, *flags, "tests/rsx_points_cpu_tests.cpp", *adapter, *link,
                "-o", qa / ("rsx_points_cpu_tests" + suffix))
            run(*compiler, *flags, "tests/headless_flip_tests.cpp", *core, *adapter, *link,
                "-o", qa / ("headless_flip_tests" + suffix))
            run(*compiler, *flags, "tests/optional/primitives_draw_prefix.cpp", *core, *adapter, *link,
                "-o", build / ("primitives_draw_prefix" + suffix))
            run(*compiler, *flags, "tests/optional/primitives_experimental_prefix.cpp", *core, *adapter, *link,
                "-o", build / ("primitives_experimental_prefix" + suffix))
            run(*compiler, *flags, "tools/inspect_public_pair_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_pair_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_nested_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_nested_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_sibling_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_sibling_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_third_sibling_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_third_sibling_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_fourth_sibling_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_fourth_sibling_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_spu_fpu_host_052.cpp", *core, *link,
                "-o", build / ("inspect_public_spu_fpu_host_052" + suffix))
            run(*compiler, *flags, "tools/inspect_public_fifth_sibling_sync.cpp", *core, *link,
                "-o", build / ("inspect_public_fifth_sibling_sync" + suffix))
            run(*compiler, *flags, "tools/inspect_public_stwx_055.cpp", *core, *link,
                "-o", build / ("inspect_public_stwx_055" + suffix))
            for name in ("inspect_public_spu_printf_event_053", "inspect_public_spu_printf_events_054", "inspect_public_spu_fesd_nan_056", "inspect_public_spu_fesd_snan_057", "inspect_public_spu_printf_sink_058", "inspect_public_spu_addx_059", "inspect_public_spu_addx_carry_060", "inspect_public_spu_fesd_negative_qnan_061", "inspect_public_spu_fesd_negative_canonical_062", "inspect_public_spu_fesd_negative_snan_063", "inspect_public_spu_printf_sink_064", "inspect_public_spu_printf_drain_065", "inspect_public_spu_sfh_066", "inspect_public_spu_sfx_067", "inspect_public_spu_sfx_068", "inspect_public_spu_printf_drain_069", "inspect_public_spu_mpys_070", "inspect_public_spu_mpyhh_071", "inspect_public_spu_mpyhha_072", "inspect_public_spu_printf_drain_073", "inspect_public_spu_mpyhhu_074", "inspect_public_spu_mpyhhau_075", "inspect_public_spu_ahi_076", "inspect_public_spu_bare_decimal_077", "inspect_public_spu_sfhi_078", "inspect_public_spu_orx_079", "inspect_public_spu_nand_080", "inspect_public_spu_eqv_081", "inspect_public_spu_andhi_082", "inspect_public_spu_orhi_083"):
                run(*compiler, *flags, f"tools/{name}.cpp", *core, *event_service, *link, "-o", build / (name + suffix))
            for name in ("inspect_public_thread_exit_wrap", "inspect_public_zombie_master", "inspect_public_detached_reuse", "inspect_public_detached_pair", "inspect_public_detached_trio", "inspect_public_detached_quartet", "inspect_public_joinable_wave", "inspect_public_multi_mutex", "inspect_public_semaphore", "inspect_public_semaphore_reuse", "inspect_public_semaphore_detached", "inspect_public_semaphore_detached_pair", "inspect_public_semaphore_detached_trio", "inspect_public_semaphore_poster_joinable", "inspect_public_semaphore_poster_second", "inspect_public_semaphore_detached_final", "inspect_public_semaphore_poster_overflow"):
                run(*compiler, *flags, f"tools/{name}.cpp", *core, *link, "-o", build / (name + suffix))
            for name in ("static1_guest_trace", "static1_process_params", "static1_live_fifo_validation", "psl1ght_sparse_public", "psl1ght_spinlock_init", "psl1ght_mmapper_reserve", "psl1ght_spinlock_lock", "psl1ght_spinlock_unlock", "psl1ght_initial_tls", "psl1ght_mmapper_object", "psl1ght_mmapper_map", "psl1ght_mapped_lwmutex", "psl1ght_rsxtimestamp_ramfs", "psl1ght_rsxtimestamp_chmod", "psl1ght_mapped_lwmutex_lock", "psl1ght_initial_tls_lwmutex"):
                run(*compiler, *flags, f"tests/optional/{name}.cpp", *core, *link, "-o", build / (name + suffix))
            # Standalone CPU texture reference, no Vulkan library or external capture.
            run(*compiler, *flags, "-Iraster-seed/include", "-Irsxseed/include", "-Irsx-draw-seed/include",
                "-Irsx-draw-seed/tests", "texture-reference/tests.cpp", "texture-reference/texture.cpp",
                "rsxseed/src/fifo.cpp", build / "ppu.o", build / "memory.o", *link,
                "-o", qa / ("texture_reference_cpu_tests" + suffix))
            run(*compiler, *flags, "-DDP4_CPU_ONLY", "vp-mov-reference/static_pair_worker.cpp",
                "vp-mov-reference/vp.cpp", "vp-mov-reference/dp4_constants.cpp", *link,
                "-o", qa / ("static_pair_cpu_reference" + suffix))
            run(*compiler, *flags, "tools/inspect_cpu_output.cpp", *core, *link, "-o", build / ("inspect_cpu_output" + suffix))
            for name, source in QA_OBSERVERS:
                run(*compiler, *flags, source, *core, *link, "-o", qa / (name + suffix))
            for name in QA_MENU_TESTS:
                run(*compiler, *flags, f"launcher/tests/{name}.cpp", *link, "-o", qa / (name + suffix))
            for generator, name, extra in QA_FIXTURES:
                run(sys.executable, "-B", "tools/" + generator, qa / name, *extra)
            runner = build / ("Cellseed-QA" + suffix)
            run(*compiler, *flags, "tools/qa_061.cpp", *link, "-o", runner)
            if args.run_qa:
                run(runner)
        if not args.test:
            return
        run(*compiler, *flags, "tools/inspect_cpu_output.cpp", *core, *link,
            "-o", build / ("inspect_cpu_output" + suffix))
        tests = sorted((ROOT / "tests").glob("*_tests.cpp"))
        tests += [ROOT / "tests" / (name + ".cpp") for name in ("ppu_022", "spu_022", "spu_mul_ops", "spu_single_ops", "spu_fused_ops", "spu_convert_ops", "spu_longjmp_ops", "spu_halfword_link_047", "spu_inbound_mailbox_049", "spu_outbound_mailbox_050", "spu_dsync_051", "spu_interrupt_mailbox_052", "ppu_stwx_055", "spu_printf_event_053", "spu_addx_059", "spu_addx_carry_060", "spu_sfh_066", "spu_sfx_067", "spu_sfx_carry_068", "spu_mpys_070", "spu_mpyhh_071", "spu_mpyhha_072", "spu_mpyhhu_074", "spu_mpyhhau_075", "spu_ahi_076", "spu_sfhi_078", "spu_orx_079", "spu_nand_080", "spu_eqv_081", "spu_andhi_082", "spu_orhi_083")]
        tests += sorted((ROOT / "launcher/tests").glob("*_test.cpp"))

        def link_test(src):
            exe = build / (src.stem + suffix)
            if src.stem == "rsx_points_cpu_tests":
                run(*compiler, *flags, src, *adapter, *link, "-o", exe)
            elif src.stem == "headless_flip_tests":
                run(*compiler, *flags, src, *core, *adapter, *link, "-o", exe)
            elif src.stem == "spu_printf_event_053":
                run(*compiler, *flags, src, *core, *event_service, *link, "-o", exe)
            else:
                run(*compiler, *flags, src, *core, *link, "-o", exe)
            return exe

        dfa = link_test(ROOT / "tests/spu_dfa_driver.cpp")
        thread_pair = link_test(ROOT / "tools/inspect_ppu_thread_pair.cpp")
        thread_tls = link_test(ROOT / "tools/inspect_ppu_thread_tls.cpp")
        dfm = link_test(ROOT / "tests/spu_dfm_048_driver.cpp")
        frds = link_test(ROOT / "tests/spu_frds_049_driver.cpp")
        fesd = link_test(ROOT / "tests/spu_fesd_052_driver.cpp")
        fesd_nan = link_test(ROOT / "tests/spu_fesd_nan_056_driver.cpp")
        fesd_snan = link_test(ROOT / "tests/spu_fesd_snan_057_driver.cpp")
        fesd_neg_qnan = link_test(ROOT / "tests/spu_fesd_negative_qnan_061_driver.cpp")
        fesd_neg_canonical = link_test(ROOT / "tests/spu_fesd_negative_canonical_062_driver.cpp")
        fesd_neg_snan = link_test(ROOT / "tests/spu_fesd_negative_snan_063_driver.cpp")
        with tempfile.TemporaryDirectory() as tmp:
            def fixture(name, *options):
                path = Path(tmp) / (name + ("-" + "-".join(o.lstrip("-") for o in options) if options else "") + ".elf")
                run(sys.executable, "-B", f"tools/make_{name}_fixture.py", *options, path)
                return path

            for exe in pool.map(link_test, tests):
                print("Testing", exe.stem, flush=True)
                if exe.stem == "cell_thread_tests":
                    run(exe, fixture("cell_thread"), fixture("cell_thread", "--prx-v4"))
                elif exe.stem == "virtual_video_tests":
                    run(exe, fixture("virtual_video"))
                elif exe.stem == "sysutil_pending_tests":
                    run(exe, fixture("sysutil_poll"))
                elif exe.stem == "flip_append_tests":
                    run(exe, fixture("flip_append"), *(fixture("flip_append", "--mode", m)
                        for m in ("no-reset", "no-buffer", "wrong-context", "invalid-id", "near-end")))
                elif exe.stem == "raster_state_tests":
                    run(exe, fixture("raster_state"), *(fixture("raster_state", "--mode", m)
                        for m in ("draw", "flip", "bad-mask", "bad-mrt", "bad-viewport", "nan",
                                  "bad-depth", "nonincrement", "truncated", "mixed-range")))
                elif exe.stem == "transform_state_tests":
                    run(exe, fixture("transform_state"), *(fixture("transform_state", "--mode", m)
                        for m in ('draw', 'flip', 'bad-load', 'bad-start', 'overflow', 'partial', 'over-method-range', 'nonincrement', 'truncated', 'mixed-range', 'missing-load')))
                elif exe.stem == "shader_parameters_tests":
                    run(exe, fixture("shader_parameters"), *(fixture("shader_parameters", "--mode", m)
                        for m in ('draw', 'flip', 'bad-input', 'bad-output', 'bad-timeout', 'bad-load', 'overflow', 'partial', 'over-method-range', 'nonincrement', 'truncated', 'missing-load')))
                elif exe.stem == "vertex_arrays_tests":
                    run(exe, fixture("vertex_arrays"), *(fixture("vertex_arrays", "--mode", m)
                        for m in ('draw', 'flip', 'bad-type', 'bad-count', 'bad-stride', 'bad-alignment', 'bad-frequency', 'bad-index-span', 'main-memory', 'offset-oob', 'rebind-oob', 'nonincrement', 'truncated', 'missing-format')))
                elif exe.stem == "fragment_binding_tests":
                    run(exe, fixture("fragment_binding"), *(fixture("fragment_binding", "--mode", m)
                        for m in ('draw', 'flip', 'bad-location', 'main-memory', 'bad-align', 'bad-high', 'offset-oob', 'bad-control', 'mixed-count', 'nonincrement', 'truncated', 'missing-address')))
                elif exe.stem == "surface_state_tests":
                    run(exe, fixture("surface_state"), *(fixture("surface_state", "--mode", m)
                        for m in ('clear', 'draw', 'flip', 'bad-dma', 'bad-format', 'bad-target', 'pitch-small', 'pitch-align', 'offset-oob', 'offset-align', 'overlap', 'bad-log', 'bad-clip', 'bad-origin', 'inactive-pitch', 'bad-window', 'bad-shader-window', 'missing-descriptor', 'dma-only')))
                elif exe.stem == "clear_state_tests":
                    run(exe, fixture("clear_state"), *(fixture("clear_state", "--mode", m)
                        for m in ('draw', 'flip', 'bad-mask', 'partial-color-write', 'depth-mask-zero', 'bad-scissor', 'plan-limit', 'nonincrement', 'truncated', 'rollback-first', 'no-color', 'no-surface')))
                elif exe.stem == "primitive_state_tests":
                    run(exe, fixture("primitive_state"), *(fixture("primitive_state", "--mode", m)
                        for m in ('begin', 'draw', 'flip', 'bad-point', 'bad-width', 'bad-bool', 'bad-factor', 'bad-mode', 'short-pattern', 'bad-invalidate', 'bad-invalidate-count', 'nonincrement', 'truncated')))
                elif exe.stem == "point_bridge_tests":
                    points = [fixture("point_bridge", "--mode", m) for m in ('normal', 'after-flip', 'after-draw', 'bad-begin', 'bad-count', 'bad-index-wrap', 'no-end', 'alias', 'bad-shader', 'two', 'two-bad-position', 'two-bad-range', 'two-flip', 'two-state')]
                    run(exe, *points)
                    run(link_owned_renderer(build), *points)
                elif exe.stem == "lv2_joinable_wave_tests":
                    run(exe, *(fixture("lv2_joinable_wave", "--mode", m) for m in ('wave-normal', 'wave-cancel', 'wave-after-detached', 'wave-join-after-exit', 'wave-capacity', 'wave-early', 'wave-detached-refuse', 'wave-stale-master', 'wave-stale-detached', 'wave-foreign', 'wave-invalid-tp', 'wave-join-other-output')))
                elif exe.stem == "lv2_semaphore_tests":
                    run(exe, *(fixture("lv2_semaphore", "--mode", m) for m in ('fifo', 'priority', 'multi-post', 'timeout-all', 'timeout-one', 'atomic-post', 'atomic-timeout', 'priority-main', 'deadlock', 'capacity', 'process-reap')))
                elif exe.stem == "lv2_semaphore_reuse_tests":
                    run(exe, *(fixture("lv2_semaphore_reuse", "--mode", m) for m in ('normal', 'after-exit', 'stale-join', 'second-raw', 'first-raw', 'third-capacity', 'before-join', 'nested-before', 'second-invalid-tp', 'detached-refusal', 'foreign-join')))
                elif exe.stem == "lv2_semaphore_detached_tests":
                    run(exe, *(fixture("lv2_semaphore_detached", "--mode", m) for m in ('normal', 'overflow', 'timeout', 'deadlock', 'main-exit-live', 'raw-exit', 'invalid-tp', 'stale-join', 'detached-capacity', 'after-reap', 'joinable-refusal', 'before-second-join', 'stale-sequential', 'both-timeout')))
                elif exe.stem == "lv2_semaphore_detached_pair_tests":
                    run(exe, *(fixture("lv2_semaphore_detached_pair", "--mode", m) for m in ('normal', 'batch', 'overflow', 'timeout', 'mixed-timeout', 'deadlock', 'third-capacity', 'after-reap', 'join-second', 'joinable-refusal', 'first-not-waiting', 'first-reaped', 'aliased-output', 'aliased-descriptor', 'aliased-name', 'main-exit-live', 'second-invalid-tp', 'second-raw-exit', 'main-timeout')))
                elif exe.stem == "lv2_semaphore_detached_trio_tests":
                    run(exe, *(fixture("lv2_semaphore_detached_trio", "--mode", m) for m in ('fifo', 'batch', 'overflow', 'deadline', 'deadline-before', 'deadlock', 'fourth-capacity', 'after-reap', 'join-third', 'joinable-refusal', 'second-not-waiting', 'first-reaped', 'first-timed', 'second-timed', 'different-semaphore', 'aliased-output', 'aliased-descriptor', 'aliased-name', 'main-exit-live', 'third-invalid-tp', 'third-raw-exit', 'main-timeout')))
                elif exe.stem == "lv2_semaphore_poster_joinable_tests":
                    run(exe, *(fixture("lv2_semaphore_poster_joinable", "--mode", m) for m in ('normal', 'overflow-poster', 'poster-capacity', 'poster-live-capacity', 'bad-arg', 'wrong-flags', 'before-third-wait', 'before-third-create', 'peer-wake', 'short-third', 'elapsed-deadline', 'aliased-output', 'aliased-descriptor', 'aliased-name', 'main-exit-live', 'poster-raw', 'poster-bad-tp', 'poster-bad-join-output', 'poster-wrong-join', 'poster-deadlock')))
                elif exe.stem == "lv2_semaphore_poster_second_tests":
                    run(exe, *(fixture("lv2_semaphore_poster_second", "--mode", m) for m in ('normal', 'overflow-second', 'second-capacity', 'second-live-capacity', 'before-first-join', 'before-first-reap', 'wrong-elapsed', 'too-late', 'wrong-arg', 'wrong-flags', 'different-descriptor', 'peer-wake', 'aliased-output', 'aliased-descriptor', 'aliased-name', 'main-exit-live', 'second-raw', 'second-bad-tp', 'second-bad-join-output', 'second-wrong-join', 'second-deadlock')))
                elif exe.stem == "lv2_multi_mutex_tests":
                    run(exe, *(fixture("lv2_multi_mutex", "--mode", m) for m in ('fifo', 'priority', 'recursive', 'timeout-all', 'timeout-one', 'atomic-unlock', 'atomic-timeout', 'priority-main', 'alias-deadline')))
                elif exe.stem == "lv2_detached_quartet_tests":
                    run(exe, *(fixture("lv2_detached_quartet", "--mode", m) for m in ('quartet-exit', 'quartet-capacity', 'joinable-capacity', 'stale-master', 'detached-join-fourth', 'fourth-foreign-join', 'fourth-invalid-tp', 'fourth-raw', 'main-exit-live', 'pair-flag', 'pair-cancel', 'pair-timeout', 'mutex-transfer', 'mutex-owner-exit')))
                elif exe.stem == "lv2_detached_reuse_tests":
                    run(exe, *(fixture("lv2_detached_reuse", "--mode", m) for m in ('fresh-reuse', 'live-capacity', 'old-master-id', 'stale-first-id', 'join-detached', 'raw-detached', 'foreign-zombie-join', 'wrong-flags', 'reuse-limit', 'orphan-join-live', 'main-exit-live', 'invalid-tp', 'child-create')))
                elif exe.stem == "lv2_detached_pair_tests":
                    run(exe, *(fixture("lv2_detached_pair", "--mode", m) for m in ('pair-exit', 'pair-capacity', 'reuse-first', 'reuse-second', 'stale-first', 'stale-second', 'foreign-join', 'second-invalid-tp', 'second-raw', 'main-exit-live')))
                elif exe.stem == "lv2_detached_trio_tests":
                    run(exe, *(fixture("lv2_detached_trio", "--mode", m) for m in ('trio-exit', 'trio-capacity', 'reuse-first', 'reuse-second', 'reuse-third', 'stale-first', 'stale-second', 'stale-third', 'foreign-join-third', 'third-invalid-tp', 'third-raw', 'main-exit-live', 'third-flag', 'third-cancel', 'third-timeout')))
                elif exe.stem == "gcm_depth_tile_metadata_tests":
                    run(exe, *(fixture("gcm_depth_tile_metadata", "--mode", m) for m in ('valid', 'comp7', 'comp8', 'comp10', 'comp11', 'comp12', 'main', 'range', 'wide')))
                elif exe.stem == "gcm_flip_handler_tests":
                    run(exe, *(fixture("gcm_flip_handler", "--mode", m) for m in ('valid', 'preinit', 'unaligned', 'unmapped', 'wide', 'nonexec', 'entry-misaligned', 'entry-trap', 'toc-wrong', 'toc-unaligned', 'toc-unmapped', 'toc-executable')))
                elif exe.stem == "gcm_tile_info_tests":
                    run(exe, *(fixture("gcm_tile_info", "--mode", m) for m in ('valid', 'preinit', 'wide', 'main', 'comp', 'zero-size', 'zero-pitch', 'unsupported-pitch', 'range', 'wide-location', 'wide-offset', 'wide-size', 'wide-pitch', 'wide-comp', 'wide-base', 'wide-bank', 'overflow-range')))
                elif exe.stem == "gcm_bind_tile_tests":
                    run(exe, *(fixture("gcm_bind_tile", "--mode", m) for m in ('valid', 'preinit', 'wide', 'unset', 'unset-after')))
                elif exe.stem == "gcm_tiled_pitch_tests":
                    run(exe, *(fixture("gcm_tiled_pitch", "--mode", m) for m in ('valid', 'preinit', 'wide')))
                elif exe.stem == "gcm_debug_output_tests":
                    run(exe, *(fixture("gcm_debug_output", "--mode", m) for m in ('valid', 'preinit', 'zero', 'four', 'negative', 'wide')))
                elif exe.stem == "lv2_thread_exit_wrap_tests":
                    run(exe, *(fixture("lv2_thread_exit_wrap", "--mode", m) for m in ('all-wrapper', 'reverse-wrapper', 'mixed-raw', 'wide-value', 'bad-tp', 'parent-early', 'main-wrapper', 'registration-refused', 'private-wait', 'mutex-owner', 'tls-after-exit')))
                elif exe.stem == "lv2_zombie_master_tests":
                    run(exe, *(fixture("lv2_zombie_master", "--mode", m) for m in ('orphan-preserve', 'orphan-join', 'orphan-teardown', 'orphan-partial', 'orphan-unknown', 'orphan-output', 'orphan-double', 'orphan-before-master', 'live-child', 'raw-child')))
                elif exe.stem == "lv2_fifth_sibling_tests":
                    run(exe, *(fixture("lv2_fifth_sibling", "--mode", m) for m in ('fifth-first', 'first-first', 'bad-priority', 'sixth-refuse', 'fifth-fault', 'stack-fault', 'fifo', 'priority', 'set-all', 'cancel-all', 'cancel-alias', 'single', 'atomic-set', 'atomic-cancel', 'output-alias', 'priority-main', 'timeout-all', 'atomic-timeout', 'sleep-last')))
                elif exe.stem == "lv2_fourth_sibling_tests":
                    run(exe, *(fixture("lv2_fourth_sibling", "--mode", m) for m in ('fourth-first', 'first-first', 'bad-priority', 'fifth-refuse', 'fourth-fault', 'stack-fault', 'fifo', 'priority', 'set-all', 'cancel-all', 'cancel-alias', 'single', 'atomic-set', 'atomic-cancel', 'output-alias', 'priority-main')))
                elif exe.stem == "lv2_third_sibling_tests":
                    run(exe, *(fixture("lv2_third_sibling", "--mode", m) for m in ('third-first', 'first-first', 'third-fault', 'bad-priority', 'bad-descriptor', 'detached', 'fourth-sibling', 'foreign-join', 'parent-early-exit', 'join-other-output', 'third-foreign-join', 'stack-fault', 'flag-wake', 'mutex-transfer', 'timer-sleep', 'timer-zero', 'timer-limit', 'timer-order', 'timer-same', 'main-sleep')))
                elif exe.stem == "lv2_sibling_thread_tests":
                    run(exe, *(fixture("lv2_sibling_thread", "--mode", m) for m in ('second-first', 'first-first', 'sibling-fault', 'bad-priority', 'bad-descriptor', 'detached', 'third-sibling', 'foreign-join', 'parent-early-exit', 'join-other-output', 'sibling-foreign-join', 'stack-fault', 'flag-wake', 'mutex-transfer')))
                elif exe.stem == "lv2_nested_thread_tests":
                    run(exe, *(fixture("lv2_nested_thread", "--mode", m) for m in ('normal', 'early-exit', 'nested-fault', 'bad-descriptor', 'detached', 'foreign-join', 'parent-early-exit', 'third-level', 'sibling', 'join-output', 'nested-foreign-join', 'stack-fault', 'flag-wake', 'mutex-transfer', 'flag-two-refuse')))
                elif exe.stem == "lv2_pair_mutex_tests":
                    run(exe, *(fixture("lv2_pair_mutex", "--mode", m) for m in ('handoff', 'recursive', 'nonrecursive', 'timeout', 'deadlock', 'reverse', 'worker-held-exit', 'main-held-exit', 'reap', 'forged', 'mixed', 'mixed-equal', 'priority', 'priority-bad')))
                elif exe.stem == "lv2_pair_flags_tests":
                    run(exe, *(fixture("lv2_pair_flags", "--mode", m) for m in ('wake', 'cancel', 'timeout', 'deadlock', 'single', 'dual', 'reverse', 'reverse-fault', 'bad-output', 'dual-timeout', 'dual-alias', 'cancel-alias', 'and-clear-all', 'immediate', 'exit-reap')))
                elif exe.stem == "lv2_thread_pair_tests":
                    run(exe, *(fixture("lv2_thread_pair", "--mode", m) for m in ("normal", "worker-fault", "worker-unsupported", "detached")))
                elif exe.stem == "headless_flip_tests":
                    run(exe, *(fixture("point_bridge", "--mode", m) for m in ('flip-good', 'flip-wrong-id', 'flip-wrong-desc', 'flip-early', 'flip-unknown', 'flip-second-fail', 'flip-duplicate', 'flip-no-reset')))
                elif exe.stem == "spu_printf_event_053":
                    run(exe)
                    run(exe, "--drainable-sink")
                    run(exe, "--drainable-sink-2m")
                    run(exe, "--drainable-sink-4m")
                elif exe.stem.startswith("prx_"):
                    name = exe.stem[4:-6]
                    run(exe, fixture(name + "_import" if name in ("runtime", "libc") else name))
                else:
                    run(exe)
    run(sys.executable, "-B", "tests/test_ram_output.py", app)
    run(sys.executable, "-B", "tests/test_spu_dfa.py", dfa)
    run(sys.executable, "-B", "tests/test_large_tty_cli.py", app)
    run(sys.executable, "-B", "tests/test_event_flags_cli.py", app)
    run(sys.executable, "-B", "tests/test_event_immediate_cli.py", app)
    run(sys.executable, "-B", "tests/test_event_timed_cli.py", app)
    run(sys.executable, "-B", "tests/test_event_cancel_cli.py", app)
    run(sys.executable, "-B", "tests/test_ppu_thread_pair.py", thread_pair)
    run(sys.executable, "-B", "tests/test_ppu_thread_tls.py", thread_tls)
    run(sys.executable, "-B", "tests/spu_elf_cli.py", app)
    run(sys.executable, "-B", "tests/test_lv2_thread_pair.py", app, build / ("lv2_thread_pair_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_pair_flags.py", app, build / ("lv2_pair_flags_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_pair_mutex.py", app, build / ("lv2_pair_mutex_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_nested_thread.py", app, build / ("lv2_nested_thread_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_sibling_thread.py", app, build / ("lv2_sibling_thread_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_third_sibling.py", app, build / ("lv2_third_sibling_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_fourth_sibling.py", app, build / ("lv2_fourth_sibling_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_joinable_wave.py", app, build / ("lv2_joinable_wave_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_multi_mutex.py", app, build / ("lv2_multi_mutex_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore.py", app, build / ("lv2_semaphore_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_reuse.py", app, build / ("lv2_semaphore_reuse_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_detached.py", app, build / ("lv2_semaphore_detached_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_detached_pair.py", app, build / ("lv2_semaphore_detached_pair_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_detached_trio.py", app, build / ("lv2_semaphore_detached_trio_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_poster_joinable.py", app, build / ("lv2_semaphore_poster_joinable_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_semaphore_poster_second.py", app, build / ("lv2_semaphore_poster_second_tests" + suffix))
    run(sys.executable, "-B", "tests/test_resolve_test_program.py")
    run(sys.executable, "-B", "tests/test_lv2_detached_quartet.py", app, build / ("lv2_detached_quartet_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_detached_reuse.py", app, build / ("lv2_detached_reuse_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_detached_pair.py", app, build / ("lv2_detached_pair_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_detached_trio.py", app, build / ("lv2_detached_trio_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_thread_exit_wrap.py", app, build / ("lv2_thread_exit_wrap_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_zombie_master.py", app, build / ("lv2_zombie_master_tests" + suffix))
    run(sys.executable, "-B", "tests/test_lv2_fifth_sibling.py", app, build / ("lv2_fifth_sibling_tests" + suffix))
    run(sys.executable, "-B", "tests/test_spu_dfm_048.py", dfm)
    run(sys.executable, "-B", "tests/test_spu_dfm_invalid_050.py", dfm)
    run(sys.executable, "-B", "tests/test_spu_frds_049.py", frds)
    run(sys.executable, "-B", "tests/test_spu_frds_canonical_051.py", frds)
    run(sys.executable, "-B", "tests/test_spu_fesd_052.py", fesd)
    run(sys.executable, "-B", "tests/test_spu_fesd_nan_056.py", fesd_nan)
    run(sys.executable, "-B", "tests/test_spu_fesd_snan_057.py", fesd_snan)
    run(sys.executable, "-B", "tests/test_spu_fesd_negative_qnan_061.py", fesd_neg_qnan)
    run(sys.executable, "-B", "tests/test_spu_fesd_negative_canonical_062.py", fesd_neg_canonical)
    run(sys.executable, "-B", "tests/test_spu_fesd_negative_snan_063.py", fesd_neg_snan)
    for script in ("tests.py", "test_tex.py", "test_mul.py", "test_add.py", "test_precision_policy.py", "test_rgb565.py", "test_d1rgb555.py", "test_d8rgb888.py", "test_dp3.py", "test_half_constant.py", "test_frc.py", "test_min.py", "test_max.py", "test_flr.py", "test_frc_pair.py", "test_mad.py", "test_mad_frc.py", "test_natural_prefix.py", "test_experimental_sin_prefix.py", "test_agreement_mad_prefix.py"):
        subprocess.run([sys.executable, "-B", script], cwd=ROOT / "fp-mov-reference", check=True)
    matrix = build / ("rsx-matrix-inspect" + suffix)
    run(*compiler, *flags, "rsx-matrix-draw-reference/main.cpp", "rsx-matrix-draw-reference/bridge.cpp",
        "vp-mov-reference/vp.cpp", "vp-mov-reference/dp4_constants.cpp", *link, "-o", matrix)
    run(sys.executable, "-B", "rsx-matrix-draw-reference/tests.py", matrix)
    pair_cpu = build / ("static_pair_cpu_reference" + suffix)
    run(*compiler, *flags, "-DDP4_CPU_ONLY", "vp-mov-reference/static_pair_worker.cpp",
        "vp-mov-reference/vp.cpp", "vp-mov-reference/dp4_constants.cpp", *link, "-o", pair_cpu)
    subprocess.run([sys.executable, "-B", "static_pair.py", pair_cpu], cwd=ROOT / "vp-mov-reference", check=True)
    print(f"PASS: {len(tests)} native binaries, RAMFS/large TTY CLI and RSX reference/event-flag/immediate/timed tests and owned POINTS adapter")


if __name__ == "__main__":
    main()
