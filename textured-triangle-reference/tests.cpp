#include "fixtures.hpp"
#include <algorithm>
int main() {
    using namespace textured_fixture;
    for(auto mode : {Variant::original,Variant::reversed_uv,Variant::clipped,Variant::clamp,Variant::moved}) {
        auto [cmd,vertices,mem]=inputs(mode);
        CHECK(software(decode(cmd,vertices,mem))==expected(mode));
    }
    const auto pristine=inputs(Variant::original);
    auto rejects=[](const Inputs& q){ bool refused=false;try{(void)decode(q.fifo,q.vertices,q.texture);}
      catch(const std::invalid_argument&){refused=true;}CHECK(refused);};
    auto set=[](Bytes& b,unsigned at,unsigned w){auto f=texture_fixture::words({w});std::copy(f.begin(),f.end(),b.begin()+at);};
    // Also cover attr1 bound at offset zero, padded stride 12, and position
    // storage shifted to offset 36. Neither field is assumed adjacent to the other.
    auto inter=pristine;
    inter.vertices.clear();
    for(unsigned i=0;i<3;++i) {
        inter.vertices.insert(inter.vertices.end(),pristine.vertices.begin()+48+8*i,pristine.vertices.begin()+56+8*i);
        append(inter.vertices,texture_fixture::words({0xdeadbeef}));
    }
    inter.vertices.insert(inter.vertices.end(),pristine.vertices.begin(),pristine.vertices.begin()+48);
    set(inter.fifo,64,0x00000c22);set(inter.fifo,72,0);set(inter.fifo,88,36);
    CHECK(software(decode(inter.fifo,inter.vertices,inter.texture))==expected(Variant::original));
    for(auto [at,value]:std::array<std::array<unsigned,2>,6>{{{64,0x00000842},{64,0x00010822},{72,0x80000030},
        {72,49},{72,0x0ffffffc},{60,0x00041748}}}) {
        auto bad=pristine;set(bad.fifo,at,value);rejects(bad);
    }
    auto bad=pristine;bad.vertices.pop_back();rejects(bad);
    bad=pristine;set(bad.vertices,48,0x7fc00000);rejects(bad);
    bad=pristine;bad.fifo.erase(bad.fifo.begin()+60,bad.fifo.begin()+76);rejects(bad);
    bad=pristine;append(bad.fifo,texture_fixture::words({0x00041a08,0x30303}));rejects(bad);
    bad=pristine;bad.texture.pop_back();rejects(bad);
    // Format interpretation and deferred publication of failed snapshots.
    auto caps=cellseed_guest_fixture::capture(false);auto fmt=texture_fixture::words({0x00041744,0x822,0x00041684,48});
    append(fmt,caps.commands);
    CHECK(!rsx_draw_seed::experiment(fmt,pristine.vertices));
    auto o=rsx_draw_seed::Options{};o.attribute1_float2=true;
    auto truncated=pristine.vertices;truncated.pop_back();
    auto r=rsx_draw_seed::experiment(fmt,truncated,o);
    CHECK(!r && r.attribute1.empty() && r.decoded_vertices.empty() && r.scopes.empty() && r.pixels.empty());
    std::cout<<"software: 5 textured triangle goldens, 16/16 each; attr1 bounds/state/failure PASS\n";
}
