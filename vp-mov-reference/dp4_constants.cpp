#include "dp4_constants.hpp"
#include <stdexcept>
namespace {
std::uint32_t be(vp_mov::Bytes b,std::size_t p){
    if(p>b.size()||b.size()-p<4)throw std::invalid_argument("truncated constant packet");
    return (std::uint32_t(b[p])<<24)|(std::uint32_t(b[p+1])<<16)|
           (std::uint32_t(b[p+2])<<8)|b[p+3];
}
}
namespace vp_mov {
ConstantBank MatrixConstants::bank() const {
    if(first>464)throw std::invalid_argument("matrix block outside direct bank");
    ConstantBank out{};
    for(unsigned r=0;r<4;++r){
        auto& dst=out[first+r];dst.defined=15;
        for(unsigned c=0;c<4;++c)dst.bits[c]=words[r*4+c];
    }
    return out;
}
MatrixConstants MatrixConstants::decode(Bytes fifo){
    // Deliberately bounded capture format, derived from PSL1GHT parameter
    // block writer. A real GCM FIFO can contain other packets and state;
    // this function neither consumes nor ignores them.
    if(fifo.size()!=72&&fifo.size()!=96)throw std::invalid_argument("expected one 4-row or four 1-row constant packets");
    MatrixConstants out{};
    std::size_t pc=0;unsigned loaded=0;
    while(pc<fifo.size()){
        const auto header=be(fifo,pc);pc+=4;
        unsigned rows=0;
        if(header==((17u<<18)|0x1efcu))rows=4;
        else if(header==((5u<<18)|0x1efcu))rows=1;
        else throw std::invalid_argument("unsupported constant method/count");
        const auto first=be(fifo,pc);pc+=4;
        if(!loaded){out.first=first;if(first>464)throw std::invalid_argument("constant block exceeds bank");}
        if(loaded+rows>4||first!=out.first+loaded)throw std::invalid_argument("non-contiguous constant block");
        for(unsigned i=0;i<rows*4;++i){out.words[loaded*4+i]=be(fifo,pc);pc+=4;}
        loaded+=rows;
    }
    if(loaded!=4)throw std::invalid_argument("incomplete constant block");
    return out;
}
}
