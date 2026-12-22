#include "pass.hpp"
#include <stdexcept>
namespace combined_ref {
namespace {
void big(Bytes& b,std::uint32_t word) {
    for(unsigned shift:{24u,16u,8u,0u}) b.push_back(static_cast<std::uint8_t>(word>>shift));
}
struct Split final : rsxseed::MethodSink {
    Bytes texture,geometry;
    std::array<Bytes,2> depth;
    unsigned ended=0;bool active=false,geometry_started=false;
    rsxseed::WriteResult write(const rsxseed::Method& m) override {
        using R=rsxseed::WriteResult;
        if(m.subchannel) return R::unsupported_method;
        if(ended>=2) return R::unsupported_value; // don't ignore trailing state/actions
        const bool tex=(m.offset>=0x1a00 && m.offset<=0x1a18) || m.offset==0x1840;
        const bool clear=m.offset==0x1d8c || m.offset==0x1d94;
        const bool z=clear || m.offset==0x0a6c || m.offset==0x0a70 || m.offset==0x0a74 || m.offset==0x0100;
        Bytes* path=nullptr;
        if(tex) {
            if(geometry_started) return R::unsupported_value;
            path=&texture;
        }else if(z){
            if(active || (clear && geometry_started)) return R::unsupported_value;
            path=&depth[ended];
        }else {
            geometry_started=true;path=&geometry;
            if(m.offset==0x1808) {
                if(m.value==5 && !active) active=true;
                else if(m.value==0 && active) {active=false;++ended;}
                else return R::unsupported_value;
            }
        }
        if(path->size()+8>4096) return R::work_limit;
        big(*path,0x40000u|m.offset);big(*path,m.value);return R::ok;
    }
};
}

Pass decode(const Bytes& fifo,const Bytes& vertices,const Bytes& texmem,
            std::array<std::uint16_t,2> z) {
    if(fifo.size()>4096 || vertices.size()>65536)throw std::invalid_argument("combined capture budget exceeded");
    Split split;const auto replay=rsxseed::replay_be(fifo,{0,0,1024},split);
    if(replay.fault!=rsxseed::Fault::none || split.active || split.ended!=2)
        throw std::invalid_argument("need exactly two valid ordered draw scopes with initial texture/depth state");
    auto tex=texture_ref::Texture::decode(split.texture,texmem);
    rsx_draw_seed::Options opts{};opts.attribute1_float2=true;
    const auto mesh=rsx_draw_seed::experiment(split.geometry,vertices,opts);
    if(!mesh)throw std::invalid_argument(mesh.error);
    if(mesh.primitives!=2 || mesh.scopes.size()!=2 || mesh.scopes[0].end!=3 || mesh.scopes[1].end!=6 ||
       mesh.decoded_vertices.size()!=6 || mesh.attribute1.size()!=6) throw std::invalid_argument("expected one triangle per scope");
    auto prepare=[&](unsigned i) {
        const auto j=i*3;
        const auto& p=mesh.decoded_vertices;const auto& u=mesh.attribute1;
        return Prepared{tex,{p[j],p[j+1],p[j+2]},{u[j],u[j+1],u[j+2]},mesh.scopes[i].scissor};
    };
    std::array<Prepared,2> ds{prepare(0),prepare(1)};
    std::vector<depth_ref::Step> steps;
    constexpr Pixel first{255,0,0,255},second{0,255,0,255};
    for(unsigned i=0;i<2;++i){
        auto pos=ds[i].positions;
        for(auto& v:pos) v.color=i?second:first;
        steps.push_back({split.depth[i],depth_ref::Primitive{pos,ds[i].scissor,z[i]}});
    }
    const auto tracked=depth_ref::run(steps);
    if(!tracked || tracked.draws.size()!=2 || tracked.clears!=1) throw std::invalid_argument("single initial supported depth clear and explicit controls required");
    // Unique *diagnostic* colors track ownership in the depth reference, independent
    // of texel color/alpha (transparent black can itself be a valid painted texel).
    const std::array colors{software(ds[0]),software(ds[1])};
    Image composed{};
    for(unsigned i=0;i<16;++i){
        const auto owner=(*tracked.color)[i];
        if(owner==first)composed[i]=colors[0][i];
        else if(owner==second)composed[i]=colors[1][i];
        else if(owner!=Pixel{})throw std::logic_error("unexpected diagnostic owner");
    }
    return {std::move(ds),{tracked.draws[0].settings,tracked.draws[1].settings},z,composed,*tracked.depth};
}
}
