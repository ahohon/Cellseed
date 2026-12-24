#include "cellseed/cpu.hpp"
#include "cellseed/mfc.hpp"
#include "spu_positive_dfa.hpp"
#include "spu_dfm.hpp"
#include "spu_frds.hpp"
#include "spu_fesd.hpp"
#include "spu_single_sum.hpp"
#include "spu_single_convert.hpp"
#include <bit>

namespace cellseed {
namespace {
constexpr std::uint32_t sign_extend(std::uint32_t value, unsigned bits) {
    const auto sign = 1u << (bits - 1);
    return ((value & ((sign << 1) - 1)) ^ sign) - sign;
}
// Architectural byte index zero is the most significant byte of word lane zero.
constexpr std::uint32_t byte_at(const Spu::Quad& q, unsigned k) {
    return (q[k / 4] >> (24u - 8u * (k % 4))) & 0xffu;
}
template<class F> Spu::Quad make_bytes(F fn) {
    Spu::Quad dst{};
    for (unsigned k = 0; k < 16; ++k)
        dst[k / 4] |= fn(k) << (24u - 8u * (k % 4));
    return dst;
}
// Sign extension returns unsigned bits, so signed products and adds below
// are modulo 2^32 without host signed overflow or implementation-defined casts.
constexpr std::uint32_t mpy_signed(std::uint32_t a, std::uint32_t b) {
    return sign_extend(a, 16) * sign_extend(b, 16);
}
// Single-precision SPU comparisons always use extended-range mode (ISA
// 1.2 pp. 195-196, 231-234): zero exponent is zero regardless of fraction
// and sign; exponent 255 is finite. No host IEEE float conversion needed.
constexpr std::uint32_t sp_compare_value(std::uint32_t x) {
    return (x & 0x7f800000u) ? x : 0u;
}
constexpr std::uint32_t sp_order_key(std::uint32_t x) {
    // Canonical sign-magnitude -> increasing unsigned numeric order.
    return (x & 0x80000000u) ? ~x : (x ^ 0x80000000u);
}
struct SpProduct { std::uint32_t bits, flags; };
// Exact 24-bit significand product, extended exponent, truncation toward zero.
// FPSCR's low three bits in each word record OVF=4, UNF=2, DIFF=1.
constexpr SpProduct sp_multiply(std::uint32_t a, std::uint32_t b) {
    constexpr std::uint32_t fmask=0x007fffffu;
    const int ea=static_cast<int>((a>>23)&255u), eb=static_cast<int>((b>>23)&255u);
    std::uint32_t flags=(ea==255 || eb==255 || (!ea && (a&fmask)) || (!eb && (b&fmask))) ? 1u : 0u;
    if (!ea || !eb) return {0u,flags}; // zero exponent input -> true zero, not underflow
    const std::uint64_t product=std::uint64_t{(a&fmask)|0x00800000u}*((b&fmask)|0x00800000u);
    const bool carry=(product >> 47)!=0;
    const unsigned shift=carry ? 24u : 23u;
    const int exponent=ea+eb-127+(carry ? 1 : 0);
    const std::uint32_t sign=(a^b)&0x80000000u;
    if (exponent<1) return {0u,flags|3u}; // nonzero exact result smaller than Smin
    // Detect overflow before truncation, even if truncated significand is max.
    if (exponent>255 || (exponent==255 && product>(std::uint64_t{0xffffffu}<<shift)))
        return {sign|0x7fffffffu,flags|5u};
    if (exponent==255) flags|=1u;
    return {sign|(static_cast<std::uint32_t>(exponent)<<23)|(static_cast<std::uint32_t>(product>>shift)&fmask),flags};
}
constexpr auto mask = Spu::local_size - 1;
}

Result Spu::step_with_channels(MfcChannels* channels) {
    const auto cia = pc;
    if (cia & 3u) return {Stop::alignment, 0, cia, 0};
    std::uint32_t w;
    if (!local.fetch32(cia, w)) return {Stop::memory, 0, cia, 0};
    const auto rt = w & 127u;
    const auto ra = (w >> 7) & 127u;
    const auto rb = (w >> 14) & 127u;
    const auto i10 = sign_extend(w >> 14, 10);
    const auto i16 = (w >> 7) & 0xffffu;
    const auto disp = sign_extend(i16, 16) << 2;
    auto next = (cia + 4) & mask;
    const auto transfer = [&](std::uint32_t addr, bool write) {
        addr &= mask & ~15u;  // 16-byte aligned, fixed 256 KiB local store
        for (unsigned i = 0; i != 4; ++i) {
            if (write) local.write(addr + 4 * i, 4, gpr[rt][i]);
            else gpr[rt][i] = static_cast<std::uint32_t>(local.read(addr + 4 * i, 4));
        }
    };
    if ((w & 0xffffc000u) == 0) {
        pc = next;
        return {Stop::signal, 1, cia, w, w & 0x3fffu};
    }
    if ((w >> 28) == 0x8 || (w >> 28) == 0xb || (w >> 28) >= 0xc) { // 4-register format
        const auto rd = (w >> 21) & 127u;
        const auto& a = gpr[ra];
        const auto& b = gpr[rb];
        const auto& c = gpr[rt]; // low 7 bits are RC, not the destination
        if ((w >> 28) == 0x8) { // selb, independently per bit
            for (unsigned i = 0; i != 4; ++i)
                gpr[rd][i] = (a[i] & ~c[i]) | (b[i] & c[i]);
        } else if ((w >> 28) == 0xc) { // mpya: signed low-half products plus RC (modulo 2^32)
            for (unsigned i = 0; i != 4; ++i)
                gpr[rd][i] = mpy_signed(a[i], b[i]) + c[i];
        } else if ((w >> 28) >= 0xd) { // fnms/fma/fms: exact fused products and sums
            const unsigned mode=(w>>28)==0xe ? 0u : (w>>28)==0xf ? 1u : 2u;
            Quad out{}, status=fpscr_;
            for (unsigned i=0;i<4;++i) {
                const auto v=spu_single_sum::fused(a[i],b[i],c[i],mode);
                out[i]=v.bits;
                status[i]|=v.flags;
            }
            gpr[rd]=out;
            fpscr_=status;
        } else { // shufb: materialize every source byte before committing RT
            gpr[rd] = make_bytes([&](unsigned i) {
                const auto ctrl = byte_at(c, i);
                if (ctrl < 0x80) return byte_at((ctrl & 16) ? b : a, ctrl & 15u);
                return ctrl < 0xc0 ? 0u : (ctrl < 0xe0 ? 0xffu : 0x80u);
            });
        }
    } else if ((w >> 25) == 0x09) { // hbrr: all remaining bits are ROH/I16/ROL
        // Prediction only: do not branch, access a target, or model timing.
    } else if ((w >> 25) == 0x21) { // ila
        gpr[rt].fill((w >> 7) & 0x3ffffu);
    } else {
        switch (w >> 24) {
        case 0x04: // ori (lr is the zero-immediate assembler alias)
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] | i10;
            break;
        case 0x05: { // orhi: OR each halfword with sign-extended I10 (ISA 1.2 p.105)
            const auto imm=i10&0xffffu;
            const auto pattern=(imm<<16)|imm;
            for(unsigned i=0;i<4;++i)gpr[rt][i]=gpr[ra][i]|pattern;
            break;
        }
        case 0x0c: // sfi: immediate minus RA in each unsigned word (modulo 2^32)
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = i10 - gpr[ra][i];
            break;
        case 0x0d: { // sfhi: signed-I10 minus each halfword in RA, modulo 2^16 (ISA 1.2 p.63)
            Quad out{};
            const auto imm=i10&0xffffu;
            for(unsigned i=0;i<4;++i){
                const auto a=gpr[ra][i];
                out[i]=((imm-(a>>16))<<16)|((imm-a)&0xffffu);
            }
            gpr[rt]=out;
            break;
        }
        case 0x14: // andi with sign-extended 10-bit immediate
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] & i10;
            break;
        case 0x15: { // andhi: AND each halfword with sign-extended I10 (ISA 1.2 p.100)
            const auto imm=i10&0xffffu;
            const auto pattern=(imm<<16)|imm;
            for(unsigned i=0;i<4;++i)gpr[rt][i]=gpr[ra][i]&pattern;
            break;
        }
        case 0x1c: // ai
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] + i10;
            break;
        case 0x1d: { // ahi: eight independent signed-I10 halfword sums, modulo 2^16 (ISA 1.2 p.59)
            Quad out{};
            const auto imm=i10&0xffffu;
            for(unsigned i=0;i<4;++i){
                const auto a=gpr[ra][i];
                out[i]=(((a>>16)+imm)<<16)|((a+imm)&0xffffu);
            }
            gpr[rt]=out;
            break;
        }
        case 0x24: transfer(gpr[ra][0] + (i10 << 4), true); break;
        case 0x34: transfer(gpr[ra][0] + (i10 << 4), false); break;
        case 0x4c: // cgti: compare signed 32-bit words by biasing both sign bits
            for (unsigned i = 0; i != 4; ++i)
                gpr[rt][i] = (gpr[ra][i] ^ 0x80000000u) > (i10 ^ 0x80000000u) ? 0xffffffffu : 0u;
            break;
        case 0x5c: // clgti: sign-extend I10, then compare as UNSIGNED words
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] > i10 ? 0xffffffffu : 0u;
            break;
        case 0x5e: // clgtbi: unsigned bytes vs low eight bits of I10 (IBM SPU ISA 1.2 p.169)
            gpr[rt] = make_bytes([&](unsigned i) {
                return byte_at(gpr[ra], i) > (i10 & 0xffu) ? 0xffu : 0u;
            });
            break;
        case 0x74: // mpyi: signed low halfword times signed I10
            for (unsigned i = 0; i != 4; ++i)
                gpr[rt][i] = mpy_signed(gpr[ra][i], i10);
            break;
        case 0x75: // mpyui: sign-extend I10 to 16 bits, then multiply unsigned
            for (unsigned i = 0; i != 4; ++i)
                gpr[rt][i] = (gpr[ra][i] & 0xffffu) * (i10 & 0xffffu);
            break;
        case 0x76: { // cflts/cfltu/csflt/cuflt: RI8, not the surrounding RI10 format
            const unsigned form=(w>>22)&3u, encoded=(w>>14)&255u;
            const bool to_float=form>=2u, is_unsigned=(form&1u)!=0;
            const unsigned bias=to_float?155u:173u;
            if(encoded>bias || bias-encoded>127u)
                return {Stop::unsupported, 0, cia, w}; // undefined scale: no mutation
            const unsigned scale=bias-encoded;
            Quad out{},status=fpscr_;
            for(unsigned i=0;i<4;++i) {
                if(to_float) {
                    const auto v=spu_single_convert::to_float(gpr[ra][i],is_unsigned,scale);
                    out[i]=v.bits;status[i]|=v.flags;
                } else out[i]=spu_single_convert::to_integer(gpr[ra][i],is_unsigned,scale);
            }
            gpr[rt]=out;fpscr_=status;
            break;
        }
        case 0x7c: // ceqi: compare each complete word with signed I10
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = (gpr[ra][i] == i10) ? 0xffff'ffffu : 0u;
            break;
        case 0x7e: // ceqbi: top two bits of I10 do not participate
            gpr[rt] = make_bytes([&](unsigned i) {
                return byte_at(gpr[ra], i) == (i10 & 0xffu) ? 0xffu : 0u;
            });
            break;
        case 0x44: // xori
            for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] ^ i10;
            break;
        case 0x45: { // xorhi: XOR each halfword with sign-extended I10 (ISA 1.2 p.110)
            const auto imm=i10&0xffffu;
            const auto pattern=(imm<<16)|imm;
            for(unsigned i=0;i<4;++i)gpr[rt][i]=gpr[ra][i]^pattern;
            break;
        }
        default: {
            bool decoded = true;
            switch (w >> 23) {
            case 0x040: if (gpr[rt][0] == 0) next = (cia + disp) & mask; break;
            case 0x041: transfer(disp, true); break;
            case 0x042: if (gpr[rt][0] != 0) next = (cia + disp) & mask; break;
            case 0x046: // brhnz: nonzero right halfword of preferred word; IBM SPU ISA 1.2 p.184
                if (gpr[rt][0] & 0xffffu) next = (cia + disp) & mask;
                break;
            case 0x047: transfer(cia + disp, true); break;
            case 0x060: next = disp & mask; break;
            case 0x061: transfer(disp, false); break;
            case 0x064: next = (cia + disp) & mask; break;
            case 0x065: // fsmbi: I16 bit 15 selects architectural byte zero
                gpr[rt] = make_bytes([&](unsigned i) {
                    return (i16 & (1u << (15u - i))) ? 0xffu : 0u;
                });
                break;
            case 0x066: // brsl: CIA-relative branch, link in preferred word only
                gpr[rt] = {next, 0, 0, 0};
                next = (cia + disp) & mask;
                break;
            case 0x067: transfer(cia + disp, false); break;
            case 0x081: gpr[rt].fill(sign_extend(i16, 16)); break;
            case 0x083: gpr[rt].fill((i16 << 16) | i16); break; // ilh: eight copies
            case 0x082: gpr[rt].fill(i16 << 16); break;
            default: decoded = false; break;
            }
            if (decoded) break;
            switch (w >> 21) {
            case 0x00f: { // rchcnt: only explicitly modeled channels
                if(rb||!channels)return {Stop::unsupported,0,cia,w};
                if(const auto count=channels->decrementer_channel_count(ra);count)
                    gpr[rt]={*count,0,0,0};
                else if(channels->signal_only_ && (ra==3||ra==4))
                    gpr[rt]={channels->signals_[ra-3].has_value()?1u:0u,0,0,0};
                else if(ra==29&&channels->inbound_capacity_)
                    gpr[rt]={channels->inbound_count_,0,0,0};
                else if(ra==28&&channels->outbound_capacity_)
                    gpr[rt]={channels->outbound_capacity_-channels->outbound_count_,0,0,0};
                else if(ra==30&&channels->interrupt_capacity_)
                    gpr[rt]={channels->interrupt_capacity_-channels->interrupt_count_,0,0,0};
                else return {Stop::unsupported,0,cia,w};
                break;
            }
            case 0x00d: // rdch RT,CA
            case 0x10d: { // wrch CA,RT
                if (rb != 0) return {Stop::unsupported, 0, cia, w};
                if (channels == nullptr) return {Stop::channel_fault, 0, cia, w, ra};
                if ((w >> 21) == 0x00d) {
                    if(channels->decrementer_&&ra==0){
                        const auto value=channels->pop_decrementer_event();
                        if(!value)return {Stop::channel_wait,0,cia,w,ra};
                        gpr[rt]={*value,0,0,0};
                    }else if(channels->signal_only_ && (ra==3||ra==4)){
                        const auto value=channels->pop_signal(ra-3);
                        if(!value)return {Stop::channel_wait,0,cia,w,ra};
                        gpr[rt]={*value,0,0,0};
                    }else if(ra==29&&channels->inbound_capacity_){
                        const auto value=channels->pop_inbound();
                        if(!value)return {Stop::channel_wait,0,cia,w,ra};
                        gpr[rt]={*value,0,0,0};
                    }else{
                        std::uint32_t value = 0;
                        if (!channels->read(ra, value)) return {Stop::channel_fault, 0, cia, w, ra};
                        gpr[rt] = {value, 0, 0, 0};
                    }
                } else {
                    if(ra==28&&channels->outbound_capacity_){
                        // Queue admission consumes a slot; only explicit host
                        // drain acknowledges the pending word and frees it.
                        if(!channels->push_outbound(gpr[rt][0]))
                            return {Stop::channel_wait,0,cia,w,ra};
                    }else if(ra==30&&channels->interrupt_capacity_){
                        // Privileged host profile; queue admission raises
                        // M status/request state, no actual PPE IRQ delivery.
                        if(!channels->push_interrupt_outbound(gpr[rt][0]))
                            return {Stop::channel_wait,0,cia,w,ra};
                    }else if (!channels->write(ra, gpr[rt][0])) return {Stop::channel_fault, 0, cia, w, ra};
                }
                break;
            }
            case 0x201: // nop: RT is a false target; leave its full value unchanged
                if (ra || rb) return {Stop::unsupported, 0, cia, w}; // reserved
                break;
            case 0x001: break; // lnop
            case 0x003: // dsync, only explicit synchronous mailbox host profile
                if((w&0x001fffffu)||!channels||!channels->outbound_capacity_)
                    return {Stop::unsupported,0,cia,w};
                // Local loads/stores and accepted DMA already completed.
                // A conservative host-profile barrier also requires every
                // pending ordinary outbound word to have been drained.
                if(!channels->synchronous_dsync_ready())
                    return {Stop::channel_wait,0,cia,w,channels->outbound_count_?28u:30u};
                break;
            case 0x040: // sf: RB minus RA, modulo 2^32 independently in each word
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[rb][i] - gpr[ra][i];
                break;
            case 0x048: { // sfh: RB minus RA, eight independent halfwords
                Quad out{};
                for(unsigned i=0;i<4;++i){
                    const auto a=gpr[ra][i],b=gpr[rb][i];
                    const auto hi=static_cast<std::uint16_t>((b>>16)-(a>>16));
                    const auto lo=static_cast<std::uint16_t>(b-a);
                    out[i]=(std::uint32_t{hi}<<16)|lo;
                }
                gpr[rt]=out;
                break;
            }
            case 0x0c0: // a
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] + gpr[rb][i];
                break;
            case 0x0c2: { // cg: carry-out of each independent unsigned word, IBM SPU ISA 1.2 p67
                Quad out{};
                for(unsigned i=0;i<4;++i)
                    out[i]=static_cast<std::uint32_t>((std::uint64_t(gpr[ra][i])+gpr[rb][i])>>32);
                gpr[rt]=out;
                break;
            }
            case 0x042: { // bg: no-borrow flag of RB minus RA, IBM SPU ISA 1.2 p70
                Quad out{};
                for(unsigned i=0;i<4;++i)out[i]=gpr[rb][i]>=gpr[ra][i]?1u:0u;
                gpr[rt]=out;
                break;
            }
            case 0x340: { // addx: RA + RB + old RT low carry bit, word-wise
                const auto carry=gpr[rt];
                // ISA v1.2 p66 reserves the other 31 input bits of each
                // carry word. Default refuses them atomically. Explicit
                // experimental compatibility choice uses the specified
                // LSB formula for the observed public reference cases.
                Quad out{};
                const bool low_bit=addx_carry_profile_==SpuAddxCarryProfile::low_bit_only_experimental;
                for(unsigned i=0;i<4;++i){
                    if(!low_bit&&carry[i]>1u)return {Stop::unsupported,0,cia,w};
                    out[i]=gpr[ra][i]+gpr[rb][i]+(carry[i]&1u);
                }
                gpr[rt]=out;
                break;
            }
            case 0x341: { // sfx: RB - RA - (1 - old RT carry), independent words
                const auto carry=gpr[rt];
                // ISA v1.2 p69 reserves the other 31 input bits. The
                // Distinct SFX-only explicit policy uses the LSB formula
                // for observed reference cases; ADDX policy is independent.
                Quad out{};
                for(unsigned i=0;i<4;++i){
                    if(sfx_carry_profile_!=SpuSfxCarryProfile::low_bit_only_experimental&&carry[i]>1u)
                        return {Stop::unsupported,0,cia,w};
                    out[i]=gpr[rb][i]-gpr[ra][i]-(1u-(carry[i]&1u));
                }
                // Nonzero reserved input is not a hardware-exact claim. Keep a
                // sticky observer witness even after future valid instructions.
                for(const auto word:carry)if(word>1u)sfx_reserved_input_experimental_used_=true;
                gpr[rt]=out;
                break;
            }
            case 0x342: { // cgx: carry-out of RA + RB + old RT, ISA v1.2 p68
                const auto carry=gpr[rt];
                // The other 31 input bits are reserved in each word. Do not
                // apply the independent ADDX or SFX compatibility profiles.
                Quad out{};
                for(unsigned i=0;i<4;++i){
                    if(carry[i]>1u)return {Stop::unsupported,0,cia,w};
                    out[i]=static_cast<std::uint32_t>((std::uint64_t(gpr[ra][i])+gpr[rb][i]+carry[i])>>32);
                }
                gpr[rt]=out;
                break;
            }
            case 0x0c8: // ah: eight independent 16-bit sums; no inter-halfword carry
                for (unsigned i = 0; i != 4; ++i) {
                    const auto a = gpr[ra][i], b = gpr[rb][i];
                    gpr[rt][i] = (((a >> 16) + (b >> 16)) << 16) |
                                 ((a + b) & 0xffffu);
                }
                break;
            case 0x05b: // shl: each unsigned word uses its own six-bit count
                for (unsigned i = 0; i != 4; ++i) {
                    const auto n = gpr[rb][i] & 63u;
                    gpr[rt][i] = n < 32 ? gpr[ra][i] << n : 0u;
                }
                break;
            case 0x059: // rotm: independent logical right shifts, negated counts modulo 64
                for (unsigned i = 0; i != 4; ++i) {
                    const auto n = (0u - gpr[rb][i]) & 63u;
                    gpr[rt][i] = n < 32 ? gpr[ra][i] >> n : 0u;
                }
                break;
            case 0x05a: // rotma: per-word arithmetic right by negated count modulo 64
                for (unsigned i = 0; i != 4; ++i) {
                    const auto a = gpr[ra][i], n = (0u - gpr[rb][i]) & 63u;
                    const auto fill = 0u - (a >> 31u);
                    // Complement around a logical shift to sign-fill negative values.
                    gpr[rt][i] = n >= 32 ? fill : (((a ^ fill) >> n) ^ fill);
                }
                break;
            case 0x079: { // rotmi: word logical right by negated I7, modulo 64
                const auto n = (0u - rb) & 63u;
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = n < 32 ? gpr[ra][i] >> n : 0u;
                break;
            }
            case 0x07a: { // rotmai: IBM SPU ISA 1.2 p.148, arithmetic right by negated I7 modulo 64
                const auto n = (0u - rb) & 63u;
                for (unsigned i = 0; i != 4; ++i) {
                    const auto a = gpr[ra][i], fill = 0u - (a >> 31u);
                    gpr[rt][i] = n >= 32 ? fill : (((a ^ fill) >> n) ^ fill);
                }
                break;
            }
            case 0x07b: { // shli: left shift of each word; large counts zero the word
                const auto n = rb & 63u;
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = n < 32 ? gpr[ra][i] << n : 0u;
                break;
            }
            case 0x1d4: case 0x1d5: case 0x1d6: case 0x1d7:
            case 0x1f4: case 0x1f5: case 0x1f6: case 0x1f7: {
                // IBM SPU ISA 1.2 pp40–47: generate SHUFB insertion control,
                // using only the preferred word and aligned low address bits.
                const auto op=w>>21;
                const unsigned width=1u<<(op&3u);
                const auto offset=(op&0x20u)?sign_extend(rb,7):gpr[rb][0];
                const unsigned at=(gpr[ra][0]+offset)&(16u-width);
                const unsigned source=width==8?0u:4u-width;
                gpr[rt]=make_bytes([&](unsigned i){
                    return i>=at&&i<at+width?source+i-at:16u+i;
                });
                break;
            }
            case 0x1dd:   // rotqmby: negated preferred count modulo 32
            case 0x1fd: { // rotqmbyi: IBM SPU ISA1.2 p141, negated I7 modulo 32
                const auto n = (0u - ((w >> 21)==0x1dd ? gpr[rb][0] : rb)) & 31u;
                gpr[rt] = make_bytes([&](unsigned i) { return i >= n ? byte_at(gpr[ra], i - n) : 0u; });
                break;
            }
            case 0x1df:   // shlqby: count comes from the preferred word of RB
            case 0x1ff: { // shlqbyi: the same field holds I7, not a register number
                const auto n = ((w >> 21) == 0x1df ? gpr[rb][0] : rb) & 31u;
                gpr[rt] = make_bytes([&](unsigned i) { return i + n < 16 ? byte_at(gpr[ra], i + n) : 0u; });
                break;
            }
            case 0x1fb: { // shlqbii: shift the whole quad left by the low three I7 bits
                const auto n = rb & 7u;
                const auto a = gpr[ra]; // immutable original even if RA==RT
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = (a[i] << n) | ((n && i < 3) ? a[i+1] >> (32u-n) : 0u);
                break;
            }
            case 0x1dc: // rotqby: low 4 bits of RB preferred word (IBM SPU ISA 1.2 p.131)
            case 0x1fc: { // rotqbyi: form a complete quad before committing an aliased RT
                const unsigned n = ((w >> 21) == 0x1dc ? gpr[rb][0] : rb) & 15u;
                gpr[rt] = make_bytes([&](unsigned i) { return byte_at(gpr[ra], (i + n) & 15u); });
                break;
            }
            case 0x3c4: // mpy: multiply signed low halfwords, one result per word
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = mpy_signed(gpr[ra][i], gpr[rb][i]);
                break;
            case 0x3c5: // mpyh: high halfword of RA times low halfword of RB
                for (unsigned i = 0; i != 4; ++i)
                    // Only the low 16 product bits survive, independent of signedness.
                    gpr[rt][i] = ((gpr[ra][i] >> 16) * (gpr[rb][i] & 0xffffu)) << 16;
                break;
            case 0x346: { // mpyhha: signed high-halfword multiply plus old RT, modulo 2^32 (ISA 1.2 p.80)
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    out[i]=mpy_signed(gpr[ra][i]>>16,gpr[rb][i]>>16)+gpr[rt][i];
                gpr[rt]=out;
                break;
            }
            case 0x34e: { // mpyhhau: unsigned high-halfword product plus old RT, modulo 2^32 (ISA 1.2 p.82)
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    out[i]=(gpr[ra][i]>>16)*(gpr[rb][i]>>16)+gpr[rt][i];
                gpr[rt]=out;
                break;
            }
            case 0x3c6: { // mpyhh: signed high-halfword product, full 32-bit result (ISA 1.2 p.79)
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    out[i]=mpy_signed(gpr[ra][i]>>16,gpr[rb][i]>>16);
                gpr[rt]=out;
                break;
            }
            case 0x3c7: { // mpys: signed low-halfword product, sign-extended high 16 bits (ISA 1.2 p.78)
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    out[i]=sign_extend(mpy_signed(gpr[ra][i],gpr[rb][i])>>16,16);
                gpr[rt]=out;
                break;
            }
            case 0x3ce: { // mpyhhu: unsigned high-halfword product, full 32-bit result (ISA 1.2 p.81)
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    out[i]=(gpr[ra][i]>>16)*(gpr[rb][i]>>16);
                gpr[rt]=out;
                break;
            }
            case 0x3cc: // mpyu: multiply unsigned low halfwords
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = (gpr[ra][i] & 0xffffu) * (gpr[rb][i] & 0xffffu);
                break;
            case 0x2c4: // fa
            case 0x2c5: { // fs: exact extended-range single add/subtract, then truncate
                Quad out{}, status=fpscr_;
                for (unsigned i=0;i<4;++i) {
                    const auto v=spu_single_sum::add_sub(gpr[ra][i],gpr[rb][i],(w>>21)==0x2c5);
                    out[i]=v.bits;
                    status[i]|=v.flags;
                }
                gpr[rt]=out;
                fpscr_=status;
                break;
            }
            case 0x2c6: { // fm: four extended-range SPU single-precision products
                Quad out{}, status=fpscr_;
                for (unsigned i=0;i<4;++i) {
                    const auto v=sp_multiply(gpr[ra][i],gpr[rb][i]);
                    out[i]=v.bits;
                    status[i]|=v.flags;
                }
                gpr[rt]=out;
                fpscr_=status;
                break;
            }
            case 0x2c2: // fcgt
            case 0x2ca: // fcmgt
            case 0x3c2: // fceq
            case 0x3ca: { // fcmeq: none of these compares changes FPSCR
                const auto op = w >> 21;
                const bool magnitude = (op & 8u) != 0;
                const bool equal = (op & 0x100u) != 0;
                for (unsigned i = 0; i != 4; ++i) {
                    auto a = sp_compare_value(gpr[ra][i]);
                    auto b = sp_compare_value(gpr[rb][i]);
                    if (magnitude) { a &= 0x7fffffffu; b &= 0x7fffffffu; }
                    const bool condition = equal ? a == b : sp_order_key(a) > sp_order_key(b);
                    gpr[rt][i] = condition ? 0xffffffffu : 0u;
                }
                break;
            }
            case 0x3b8: { // fesd: bounded exact IEEE binary32->binary64
                if(rb)return {Stop::unsupported,0,cia,w};
                Quad out{},status=fpscr_;
                for(unsigned i=0;i<2;++i){
                    // Ignore the right source words, even arbitrary raw bits.
                    const auto raw=gpr[ra][2*i];
                    auto value=spu_fp::extend_single(raw);
                    const bool negative_signaling=fesd_nan_profile_==SpuFesdNanProfile::canonicalize_all_nan;
                    const bool negative_canonical=negative_signaling||fesd_nan_profile_==SpuFesdNanProfile::canonicalize_positive_nan_and_negative_quiet;
                    const bool negative_payload=negative_canonical||fesd_nan_profile_==SpuFesdNanProfile::canonicalize_positive_nan_and_negative_quiet_payload;
                    const bool experimental=negative_payload||fesd_nan_profile_==SpuFesdNanProfile::canonicalize_positive_nan;
                    if(!value&&(experimental||fesd_nan_profile_==SpuFesdNanProfile::canonicalize_positive_quiet_nan)&&
                       (spu_fp::is_positive_noncanonical_quiet_nan(raw)||
                        (negative_payload&&spu_fp::is_negative_noncanonical_quiet_nan(raw)))){
                        value=0x7ff8'0000'0000'0000ull;
                        status[i+1]|=0x0200u; // sticky nonpropagated NaN, ISA §9.3
                    }else if(!value&&experimental&&(spu_fp::is_positive_signaling_nan(raw)||
                              (negative_signaling&&spu_fp::is_negative_signaling_nan(raw)))){
                        value=0x7ff8'0000'0000'0000ull;
                        status[i+1]|=0x0600u; // INV and nonpropagated NAN, ISA §§9.2–9.3
                    }else if(!value&&negative_canonical&&raw==0xffc00000u){
                        // This explicit model selects the positive canonical
                        // NaN sign. IBM/IEEE treat NaN sign as uninterpreted;
                        // quiet state and zero diagnostic payload preserved.
                        value=0x7ff8'0000'0000'0000ull;
                    }
                    if(!value)return {Stop::unsupported,0,cia,w};
                    out[2*i]=static_cast<std::uint32_t>(*value>>32);
                    out[2*i+1]=static_cast<std::uint32_t>(*value);
                }
                gpr[rt]=out;fpscr_=status; // commit both slices atomically
                break;
            }
            case 0x3b9: { // frds: bounded binary64->binary32, left word each slice
                if(rb||(fpscr_[0]&0x0f00u)!=0)return {Stop::unsupported,0,cia,w};
                Quad out{},status=fpscr_;
                for(unsigned i=0;i<2;++i){
                    const auto input=(std::uint64_t{gpr[ra][2*i]}<<32)|gpr[ra][2*i+1];
                    const auto rounded=spu_fp::round_to_single(input);
                    if(!rounded)return {Stop::unsupported,0,cia,w};
                    out[2*i]=rounded->bits; // right word explicitly zero
                    status[i+1]|=rounded->flags;
                }
                gpr[rt]=out;fpscr_=status;
                break;
            }
            case 0x398: // fscrrd: all reserved fields must be zero
                if (ra || rb) return {Stop::unsupported, 0, cia, w};
                gpr[rt] = fpscr_;
                break;
            case 0x3ba: { // fscrwr: RT is a false target; unused bits read as zero
                if (rb) return {Stop::unsupported, 0, cia, w};
                constexpr Quad writable{0x0f07u, 0x3f07u, 0x3f07u, 0x0f07u};
                for (unsigned i=0;i<4;++i) fpscr_[i]=gpr[ra][i]&writable[i];
                break;
            }
            case 0x2cc:   // dfa: bounded nonnegative normal/+0 profile
            case 0x2cd:   // dfs: signed normal/zero profile, RA - RB
            case 0x2ce: { // dfm: signed normal/zero inputs; exact normal/overflow, nearest-even
                if ((fpscr_[0]&0x0f00u)!=0) return {Stop::unsupported, 0, cia, w};
                const auto lane=[](const Quad& q,unsigned i) {
                    return (std::uint64_t{q[i*2]}<<32)|q[i*2+1];
                };
                Quad out{}, status=fpscr_;
                for (unsigned i=0;i<2;++i) {
                    const auto lhs=lane(gpr[ra],i), rhs=lane(gpr[rb],i);
                    const auto opcode=w>>21;
                    const auto sum=opcode==0x2ce ? spu_fp::multiply(lhs,rhs)
                                  : opcode==0x2cd ? spu_fp::subtract(lhs,rhs)
                                                  : spu_fp::positive_add(lhs,rhs);
                    if (!sum) return {Stop::unsupported, 0, cia, w};
                    out[2*i]=static_cast<std::uint32_t>(sum->bits>>32);
                    out[2*i+1]=static_cast<std::uint32_t>(sum->bits);
                    status[i+1]|=sum->flags;
                }
                gpr[rt]=out;
                fpscr_=status;
                break;
            }
            case 0x2b6: { // xsbh: sign-extend right byte of each halfword (IBM SPU ISA 1.2 p.94)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                Quad out{};
                for (unsigned i = 0; i != 4; ++i) {
                    const auto a = gpr[ra][i];
                    const auto hi = sign_extend((a >> 16) & 0xffu, 8);
                    const auto lo = sign_extend(a & 0xffu, 8);
                    out[i] = (hi << 16) | (lo & 0xffffu);
                }
                gpr[rt] = out;
                break;
            }
            case 0x2b4: { // cntb: one population count per architectural byte (SPU ISA 1.2 p.84)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                gpr[rt] = make_bytes([&](unsigned i) {
                    return static_cast<std::uint32_t>(std::popcount(byte_at(gpr[ra], i)));
                });
                break;
            }
            case 0x2a5: // clz: four unsigned 32-bit counts; zero input gives 32
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = static_cast<std::uint32_t>(std::countl_zero(gpr[ra][i]));
                break;
            case 0x2c1: // andc: RA AND complement of RB, not complement of RA
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] & ~gpr[rb][i];
                break;
            case 0x2c9: // orc: OR RA with the bitwise complement of RB (ISA v1.2 p.103)
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] | ~gpr[rb][i];
                break;
            case 0x0c9: // nand: complement of corresponding AND bits (ISA 1.2 p.112)
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = ~(gpr[ra][i] & gpr[rb][i]);
                break;
            case 0x049: // nor: complement of the bitwise OR across all 128 bits
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = ~(gpr[ra][i] | gpr[rb][i]);
                break;
            case 0x1f0: { // orx: reduce four words to preferred word (ISA 1.2 p.107)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                const auto &a = gpr[ra];
                const auto word = a[0] | a[1] | a[2] | a[3];
                gpr[rt] = {word, 0, 0, 0}; // consume RA before RT alias write
                break;
            }
            case 0x041: // or: combine corresponding bits across all four words
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] | gpr[rb][i];
                break;
            case 0x0c1: // and
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] & gpr[rb][i];
                break;
            case 0x2c0: // clgt: compare complete unsigned words, one mask per lane
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = gpr[ra][i] > gpr[rb][i] ? 0xffffffffu : 0u;
                break;
            case 0x3c0: // ceq: compare all 32 bits of each corresponding word
                for (unsigned i = 0; i != 4; ++i)
                    gpr[rt][i] = gpr[ra][i] == gpr[rb][i] ? 0xffffffffu : 0u;
                break;
            case 0x2d0: // clgtb: unsigned comparison per byte produces 0xff or zero
                gpr[rt] = make_bytes([&](unsigned i) {
                    return byte_at(gpr[ra], i) > byte_at(gpr[rb], i) ? 0xffu : 0u;
                });
                break;
            case 0x3d0: // ceqb
                gpr[rt] = make_bytes([&](unsigned i) {
                    return byte_at(gpr[ra], i) == byte_at(gpr[rb], i) ? 0xffu : 0u;
                });
                break;
            case 0x249: // eqv: result bit is one iff corresponding source bits are equal (ISA 1.2 p.114)
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = ~(gpr[ra][i] ^ gpr[rb][i]);
                break;
            case 0x241: // xor
                for (unsigned i = 0; i != 4; ++i) gpr[rt][i] = gpr[ra][i] ^ gpr[rb][i];
                break;
            case 0x1a8: // bi RA, ordinary branch only (no interrupt enable/disable)
                if (rt || rb) return {Stop::unsupported, 0, cia, w};
                next = gpr[ra][0] & mask & ~3u;
                break;
            case 0x1a9: { // bisl: ordinary indirect branch + link (ISA 1.2 p.181)
                if (rb) return {Stop::unsupported, 0, cia, w}; // interrupt/reserved controls
                const auto target = gpr[ra][0] & mask & ~3u; // capture before RT alias write
                gpr[rt] = {next, 0, 0, 0};
                next = target;
                break;
            }
            case 0x1b6: { // fsmb: expand low 16 bits of preferred word into byte masks (SPU ISA 1.2 p.85)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                const auto bits = gpr[ra][0] & 0xffffu;
                gpr[rt] = make_bytes([&](unsigned i) {
                    return (bits & (1u << (15u-i))) ? 0xffu : 0u;
                });
                break;
            }
            case 0x1b5: { // fsmh: expand low 8 bits of preferred word into halfword masks (SPU ISA 1.2 p.86)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                const auto bits = gpr[ra][0] & 0xffu;
                Quad out{};
                for (unsigned i=0;i<8;++i)
                    if(bits & (1u << (7u-i))) out[i/2] |= 0xffffu << (16u*(1u-i%2));
                gpr[rt]=out;
                break;
            }
            case 0x1b4: { // fsm: expand low 4 bits of preferred word into word masks (SPU ISA 1.2 p.87)
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                const auto bits = gpr[ra][0] & 0xfu;
                Quad out{};
                for (unsigned i=0;i<4;++i)
                    if(bits & (1u << (3u-i))) out[i]=0xffffffffu;
                gpr[rt]=out;
                break;
            }
            case 0x1b2: { // gbb: pack each architectural byte's low bit into preferred word
                if (rb) return {Stop::unsupported, 0, cia, w}; // reserved field
                std::uint32_t collected = 0;
                for (unsigned i = 0; i < 16; ++i) collected = (collected << 1) | (byte_at(gpr[ra], i) & 1u);
                gpr[rt] = {collected, 0, 0, 0}; // commit after RA consumed even when RT aliases RA
                break;
            }
            case 0x1ac: // hbr (including P=1 inline prefetch); ISA 1.2 pp.191-192
                if (w & 0x000f0000u) return {Stop::unsupported, 0, cia, w}; // reserved
                // P=1 ignores RA but requires both pieces of RO (ROH and ROL) zero.
                if ((w & 0x00100000u) && (w & 0x0000c07fu))
                    return {Stop::unsupported, 0, cia, w};
                break;
            case 0x144: transfer(gpr[ra][0] + gpr[rb][0], true); break;
            case 0x1c4: transfer(gpr[ra][0] + gpr[rb][0], false); break;
            default: return {Stop::unsupported, 0, cia, w};
            }
            break;
        }
        }
    }
    pc = next;
    return {Stop::running, 1, cia, w};
}
Result Spu::step() { return step_with_channels(nullptr); }
Result Spu::run(std::uint64_t budget) { return run_with_channels(budget, nullptr); }
Result Spu::run_with_channels(std::uint64_t budget, MfcChannels* channels) {
    std::uint64_t retired = 0;
    while (retired < budget) {
        auto result = step_with_channels(channels);
        retired += result.retired;
        if (result.reason != Stop::running) {
            result.retired = retired;
            return result;
        }
    }
    return {Stop::budget, retired, pc, 0};
}
} // namespace cellseed

