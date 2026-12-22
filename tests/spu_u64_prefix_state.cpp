#include "cellseed/spu_elf.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace cellseed;
namespace {
using Q=Spu::Quad;using Bytes=std::vector<std::uint8_t>;
constexpr unsigned input_address=0x3000;
constexpr unsigned sh_pc=0x1bc,dfa_pc=0x1c0;
// Exact normal binary64 bits of x * 2^scale. No host FP; the 32-bit
// significand fits exactly regardless of scale (0 or 32). Handle zero first.
std::uint64_t scaled_word(std::uint32_t x,unsigned scale) {
    if (!x) return 0;
    unsigned leading=0;
    for (auto v=x;v>1;v/=2) ++leading;
    const auto frac=std::uint64_t{x-(1u<<leading)} << (52-leading);
    return (std::uint64_t{1023u+leading+scale}<<52) | frac;
}
Q pair64(std::uint64_t high,std::uint64_t low) {
    return {static_cast<std::uint32_t>(high>>32),static_cast<std::uint32_t>(high),
            static_cast<std::uint32_t>(low>>32),static_cast<std::uint32_t>(low)};
}
// Independent conversion oracle: integer quotient, remainder and parity at the
// actual integer's ULP. Does not split its input into two FP addends.
struct Converted { std::uint64_t bits; bool rounded; };
Converted from_unsigned(std::uint64_t x) {
    if (!x) return {0,false};
    unsigned e=0; for(auto v=x;v>1;v/=2)++e;
    std::uint64_t q=0,r=0;
    if(e<=52) q=x<<(52-e);
    else {
        const auto step=std::uint64_t{1}<<(e-52);
        q=x/step;r=x%step;
        if(r>step-r || (r==step-r && q%2))++q;
        if(q==(std::uint64_t{1}<<53)) {q/=2;++e;}
    }
    return {((std::uint64_t{e}+1023)<<52) | (q-(std::uint64_t{1}<<52)),r!=0};
}
class Check {
    Spu base;
    std::vector<std::uint32_t> initial;
public:
    unsigned calls=0,inexact=0;
    explicit Check(const Bytes& elf):initial(Spu::local_size/4) {
        Bytes background(Spu::local_size);
        std::uint32_t salt=420385u;
        for(auto& c:background){salt=salt*1664525u+1013904223u;c=static_cast<std::uint8_t>(salt>>24);}
        base.local.copy(0,background);auto e=load_spu_elf(elf,base.local);
        if (!e||e.entry!=0x100) throw std::runtime_error("unexpected ELF entry");
        base.pc=e.entry;
        for(unsigned n=0;n<128;++n)base.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned i=0;i<initial.size();++i)
            if(!base.local.fetch32(4*i,initial[i]))throw std::runtime_error("LS fixture extent");
    }
    void check_other_modes() const {
        constexpr unsigned scratch=0x3eff0;
        for(unsigned mode=1;mode<16;++mode) {
            Spu s=base;
            const Q flags{mode<<8,0x202,0x304,0};
            // Prime the environment *before* entering the unchanged ELF using
            // FSCRWR, then restore the setup word and register. The ELF is not patched.
            const auto temp=s.gpr[75];s.gpr[75]=flags;
            s.pc=scratch;s.local.write(scratch,4,0x77400000u|(75u<<7));
            if(s.step().reason!=Stop::running||s.floating_status()!=flags)
                throw std::runtime_error("FPSCR setup failed");
            s.gpr[75]=temp;s.local.write(scratch,4,initial[scratch/4]);s.pc=base.pc;
            auto pre=s.run(46);if(pre.reason!=Stop::budget||pre.pc!=dfa_pc)
                throw std::runtime_error("wrong pre-DFA state with non-nearest environment");
            const auto before=s.gpr;
            for(unsigned retry=0;retry<2;++retry) {
                const auto r=s.run(128);
                if(r.reason!=Stop::unsupported||r.retired||r.pc!=dfa_pc||s.pc!=dfa_pc||
                   r.opcode!=0x59834583||s.floating_status()!=flags||s.gpr!=before)
                    throw std::runtime_error("non-nearest real guest silently accepted");
            }
            for(unsigned i=0;i<initial.size();++i) {
                std::uint32_t word=0;
                if(!s.local.fetch32(4*i,word)||word!=initial[i])
                    throw std::runtime_error("non-nearest guest changed memory");
            }
        }
    }
    void run(const Q& input) {
        Spu s=base;
        for(unsigned i=0;i<4;++i)s.local.write(input_address+4*i,4,input[i]);
        const auto high=scaled_word(input[0],32),low=scaled_word(input[1],0);
        const auto fail=[&](const char* reason,std::uint64_t pos) {
            std::cerr<<reason<<" case "<<calls<<" location "<<pos<<" pc "<<s.pc<<" input "<<input[0]<<":"<<input[1]<<'\n';
            throw std::runtime_error("uint64 return mismatch");
        };
        auto r=s.run(45);
        if(r.reason!=Stop::budget||r.retired!=45||r.pc!=sh_pc||s.pc!=sh_pc)fail("pre-shift budget",s.pc);
        if(s.gpr[11]!=pair64(high,low))fail("exact high and low contributions",11);
        auto expected_gpr=s.gpr;
        expected_gpr[13]=pair64(low,0);
        r=s.step();
        if(r.reason!=Stop::running||r.pc!=sh_pc||r.retired!=1||r.opcode!=0x3fe2058d||s.pc!=dfa_pc||
           s.gpr!=expected_gpr)fail("single newly supported integer instruction",r.pc);
        const auto x=(std::uint64_t{input[0]}<<32)|input[1];
        const auto result=from_unsigned(x);
        const Q want=pair64(result.bits,low);
        expected_gpr[3]=want;
        r=s.step();
        const Q flags{0,result.rounded?0x0800u:0u,0,0};
        if(r.reason!=Stop::running||r.retired!=1||r.pc!=dfa_pc||r.opcode!=0x59834583||
           s.gpr!=expected_gpr||s.pc!=0x1c4||s.floating_status()!=flags)fail("DFA result/flags",r.pc);
        r=s.run(16);
        if(r.reason!=Stop::signal || r.detail!=0x2123 || r.pc!=0x10c || r.retired!=3 ||
           s.gpr[3]!=want || s.floating_status()!=flags)fail("guest return",r.pc);
        inexact+=result.rounded;
        if(s.gpr[0]!=Q{0x108,0,0,0}||s.gpr[1]!=base.gpr[1])fail("caller link or stack",0);
        for(unsigned n=80;n<128;++n)if(s.gpr[n]!=base.gpr[n])fail("nonvolatile register",n);
        for(unsigned i=0;i<initial.size();++i){
            const auto idx=input_address/4;
            const auto out_idx=0x3020u/4;
            const auto word=i>=idx&&i<idx+4?input[i-idx]:i>=out_idx&&i<out_idx+4?want[i-out_idx]:initial[i];
            std::uint32_t got=0;
            if(!s.local.fetch32(4*i,got)||got!=word)fail("memory including output/guards",4*i);
        }
        ++calls;
    }
};
}
int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto len=in.tellg();
    if(!in || len<52 || len>1024*1024)return 2;
    Bytes elf(static_cast<std::size_t>(len));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(elf.data()),len))return 2;
    if(scaled_word(1,32)!=0x41f0000000000000ULL || scaled_word(0xffffffffu,32)!=0x43efffffffe00000ULL ||
       scaled_word(0x80000001u,0)!=0x41e0000000200000ULL || scaled_word(0,32)!=0)return 2;
    Check test(elf);test.check_other_modes();
    test.run({0xffffffff,0x80000001,0x01234567,0xdeadbeef});
    test.run({0,0,0xffffffff,0xffffffff});
    // Every bit position of the scalar, powers with neighbours including wrap at UINT64_MAX.
    for(unsigned b=0;b<64;++b) {
        auto p=std::uint64_t{1}<<b;
        for (auto v:{p,p-1u,p+1u,~p}) {
            auto h=static_cast<std::uint32_t>(v>>32),l=static_cast<std::uint32_t>(v);
            test.run({h,l,~h,~l});
        }
    }
    const Q halves{0,1,0x80000000u,0xffffffffu};
    for(auto h:halves)for(auto l:halves)test.run({h,l,l,h});
    for(unsigned i=0;i<32;++i)for(unsigned j=0;j<32;++j)
        test.run({1u<<i,1u<<j,~(1u<<i),~(1u<<j)});
    std::uint32_t p=0x31a7e02du;
    auto rand=[&](){p=p*1664525u+1013904223u;return p;};
    for(unsigned i=0;i<2048;++i)test.run({rand(),rand(),rand(),rand()});
    // Changing only the two nonpreferred input words must not alter either prepared operand.
    for(unsigned i=0;i<256;++i)test.run({0x001fffffu,0xfffffffeu,rand(),rand()});
    auto call=[&](std::uint64_t x) {
        const auto h=static_cast<std::uint32_t>(x>>32),l=static_cast<std::uint32_t>(x);
        test.run({h,l,~h,~l});
    };
    // Two adjacent ULP buckets for every precision-losing exponent. Covers every
    // residue, even/odd halfway ties, just below/above and both exact endpoints.
    for(unsigned e=53;e<=63;++e){
        const auto bucket=std::uint64_t{1}<<(e-52), start=std::uint64_t{1}<<e;
        for(std::uint64_t i=0;i<2*bucket;++i)call(start+i);
    }
    for(std::uint64_t back=0;back<2048;++back)call(~std::uint64_t{}-back);
    if(from_unsigned(~std::uint64_t{}).bits!=0x43f0000000000000ULL||
       from_unsigned(9007199254740993ULL).bits!=0x4340000000000000ULL||
       from_unsigned(9007199254740995ULL).bits!=0x4340000000000002ULL)return 2;
    std::cout<<test.calls<<" completed uint64 calls; "<<test.inexact<<" slice-0 inexact results; both prepared "
             <<"operands, nearest-even result bits, stored output and flags, all LS/ABI checked; 15 non-nearest mode combinations stop at DFA\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
