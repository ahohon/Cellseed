#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vp_mov {
using Byte = std::uint8_t;
using Bytes = std::span<const Byte>;
struct Register {
    std::array<std::uint32_t,4> bits{}; // raw binary32 lanes
    unsigned defined=0;                 // bit 0 corresponds to x
};
using Bank = std::array<Register,16>;
using ConstantBank = std::array<Register,468>; // bounded RSX direct constant file
enum class Profile { mov_only, mov_mul, mov_mul_add, finite_minmax, direct_dp4_constants };
enum class Extreme { none, minimum, maximum };
struct Operand {
    unsigned reg=0;
    std::array<unsigned,4> read_lane{};
    bool temp=false, negative=false, constant=false;
};
struct Move {
    unsigned src, dst, lane_mask;        // normalized to bit 0 = x
    std::array<unsigned,4> read_lane;
    bool multiply=false, src_temp=false, src_negative=false, dst_temp=false;
    Operand rhs{};
    bool add=false, dot4=false, src_constant=false;
    Extreme extreme=Extreme::none;
    bool slot1() const noexcept { return multiply || dot4 || extreme!=Extreme::none; }
    bool binary() const noexcept { return slot1() || add; }
    Operand left() const { return {src,read_lane,src_temp,src_negative,src_constant}; }
};
class Program {
    std::vector<Move> moves_;
    explicit Program(std::vector<Move> moves);
public:
    static constexpr std::size_t limit=8; // fixture limit, not a hardware limit
    static Program microcode(Bytes b, Profile profile=Profile::mov_only);
    // Canonical two-packet PSL1GHT upload prefix, only slot zero. No following draw/state.
    static Program upload(Bytes prefix, Profile profile=Profile::mov_only);
    const auto& moves() const noexcept { return moves_; }
    Bank evaluate(const Bank& inputs) const;
    Bank evaluate(const Bank& inputs,const ConstantBank& constants) const;
    // Previous textured fixture push-constant ABI; only inputs 0,1 and outputs 0,7.
    std::string fixture_vertex_glsl() const;
    // Separate 112-byte push ABI: prior positions/secondary inputs + 4 vec4 constants.
    // Input slots 0 and 3, outputs POSITION/COL0 only.
    std::string fixture_matrix_color_glsl(unsigned first_constant) const;
    // Separate 124-byte authored reference: input0 POSITION, input1 Q8 COL0,
    // input2 TEX0; output0/1/7; direct matrix rows only.
    std::string fixture_matrix_tex_color_glsl(unsigned first_constant) const;
};
}
