#pragma once
#include "indexed_draw.hpp"
#include <optional>
/// Adapter only. Parser must independently validate guest ownership/addressing,
/// complete FIFO state and read/write overlaps before taking the snapshot.
namespace cellseed::rsx_ideal_draw {
enum class Toggle { unknown, off, on };
enum class AttachmentFormat { unknown, linear_xrgb8_z24s8 };
struct StateWords {
 AttachmentFormat attachment=AttachmentFormat::unknown;
 Toggle cull=Toggle::unknown,blend=Toggle::unknown,alpha_test=Toggle::unknown,
  logic=Toggle::unknown,stencil_test=Toggle::unknown,depth_test=Toggle::unknown,depth_write=Toggle::unknown;
 // Existing packet state words, not inferred defaults; unknown must be refused.
 std::optional<std::uint32_t> color_mask,shade,depth_func,front_face,depth_control,user_clip;
 std::optional<std::uint32_t> index_format,texture_format,texture_remap,texture_control,texture_filter,texture_wrap;
};
class OwnedDrawSnapshot {
 Draw shape_{}; // Stores no borrowed spans.
 std::array<std::vector<std::uint8_t>,7> bytes_;
 explicit OwnedDrawSnapshot(const Draw&);
public:
 static std::optional<OwnedDrawSnapshot> capture(const Draw&,const StateWords&) noexcept;
 Draw view() const noexcept;
 Result evaluate(Attachment a) const noexcept {return render(view(),a);}
};
}
