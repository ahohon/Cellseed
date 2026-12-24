#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>
#include <utility>
namespace cellseed::rsxtest_vp_exact {
using U=std::uint32_t;
struct Register {std::array<U,4> bits{}; U defined=0;};
using Bank=std::array<Register,16>;
struct Evaluation {Register temp; Bank out;};
enum class RoundModel { separate_rne, fused_dot_rne };
struct RoundedEvaluation {Evaluation result; const bool uncalibrated;};
struct Error : std::runtime_error {unsigned slot;Error(unsigned s,const char* why):std::runtime_error(why),slot(s){}};
struct Operand {unsigned file=0,index=0;std::array<unsigned,4> lane{};};
struct Instruction {unsigned op=0,mask=0,dst=0;bool temp=false;Operand a,b;};
class Program {
 std::vector<Instruction> instructions_;
 explicit Program(std::vector<Instruction> p):instructions_(std::move(p)){}
public:
 static Program decode(std::span<const std::uint8_t> code);
 Evaluation evaluate(const Bank& inputs,const Bank& constants) const;
 RoundedEvaluation evaluate_rounded(const Bank& inputs,const Bank& constants,RoundModel model) const;
};
}
