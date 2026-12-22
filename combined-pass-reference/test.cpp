#include "fixtures.hpp"
#include <algorithm>
int main(){
    using namespace combined_fixture;
    for(auto c:cases){
        const auto in=inputs(c);const auto r=decode(in.fifo,in.vertices,in.texture,in.z);const auto gold=expected(c);
        CHECK(r.software_rgba==gold.color && r.software_depth==gold.depth);
    }
    const auto orig=inputs(Case::far_near);
    const auto rejects=[&](Bytes fifo){bool failed=false;try{(void)decode(fifo,orig.vertices,orig.texture,orig.z);}
                                       catch(const std::invalid_argument&){failed=true;}CHECK(failed);};
    auto bad=orig.fifo;append(bad,texture_fixture::words({0x00040a70,1}));rejects(bad);
    bad=orig.fifo;bad.pop_back();rejects(bad);
    const auto first=texture_fixture::words({0x00041808,5});
    const auto stop=texture_fixture::words({0x00041808,0});
    auto insert_after=[&](const Bytes& pattern,const Bytes& injection){
        auto copy=orig.fifo;const auto where=std::search(copy.begin(),copy.end(),pattern.begin(),pattern.end());
        CHECK(where!=copy.end());copy.insert(where+pattern.size(),injection.begin(),injection.end());return copy;
    };
    rejects(insert_after(first,texture_fixture::words({0x00040a70,0})));
    rejects(insert_after(stop,depth_fixture::clear()));
    rejects(insert_after(stop,texture_fixture::words({0x00041a08,0x30303})));
    rejects(insert_after(stop,texture_fixture::words({0x00040a6c,0x300})));
    bad=orig.fifo;bad.erase(bad.begin()+60,bad.begin()+60+24);rejects(bad); // no clear
    std::cout<<"software combined pass: 8 exact color + depth goldens, strict ordered state PASS\n";
}
