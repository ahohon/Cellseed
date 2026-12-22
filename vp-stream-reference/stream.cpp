#include "stream.hpp"
#include <bit>
#include <map>
#include <optional>
#include <stdexcept>
namespace vp_stream {
namespace {
[[noreturn]] void fail(const char* msg){throw std::invalid_argument(msg);}
std::uint32_t be(const Bytes& b,std::size_t i){
    return (std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|(std::uint32_t(b[i+2])<<8)|b[i+3];
}
void word(Bytes& b,std::uint32_t v){for(int s:{24,16,8,0})b.push_back(static_cast<std::uint8_t>(v>>s));}
void method(Bytes& b,unsigned m,std::uint32_t value){word(b,0x40000u|m);word(b,value);}
vp_mov::Register slot(std::int32_t x,std::int32_t y){
    return {{std::bit_cast<std::uint32_t>(x/256.f),std::bit_cast<std::uint32_t>(y/256.f),0,0x3f800000u},15};
}
Image check_vertices(const textured_ref::Prepared& d,const vp_mov::Program& vp){
    auto out=d;
    const auto q=[](std::uint32_t bits){
        const auto v=std::bit_cast<float>(bits)*256.f;
        if(!(v>=-4096 && v<=4096) || static_cast<int>(v)!=v)fail("shader output outside exact fixture Q8");
        return static_cast<std::int32_t>(v);
    };
    for(unsigned i=0;i<3;i++){
        vp_mov::Bank in{};
        in[0]=slot(d.positions[i].x,d.positions[i].y);in[1]=slot(d.uv[i].a,d.uv[i].b);
        const auto o=vp.evaluate(in);
        if(o[0].defined!=15 || (o[7].defined&3)!=3 || (o[0].bits[2]&0x7fffffffu)!=0 || o[0].bits[3]!=0x3f800000u)
            fail("only orthographic POSITION and defined TEX0.xy");
        out.positions[i].x=q(o[0].bits[0]);out.positions[i].y=q(o[0].bits[1]);
        out.uv[i]={q(o[7].bits[0]),q(o[7].bits[1])};
    }
    return textured_ref::software(out);
}
bool texture_method(unsigned m){return (m>=0x1a00 && m<=0x1a18) || m==0x1840;}
bool vertex_method(unsigned m){
    switch(m){case 0x1740:case 0x1744:case 0x1680:case 0x1684:case 0x1714:case 0x08c0:case 0x08c4:return true;default:return false;}
}
enum class Phase { normal, code, attributes, results, timeout };
}
Plan prepare(const Bytes& fifo,const Bytes& verts,const Bytes& tex){
    if(fifo.empty()||fifo.size()>fifo_cap||fifo.size()%4||verts.size()>vertex_cap||tex.size()>texture_cap)
        fail("bad capture size");
    Plan plan;Phase phase=Phase::normal;unsigned loading=0;Bytes pending;
    // Only whole programs beginning at known instruction boundaries can be selected.
    std::map<unsigned,std::shared_ptr<const Executable>> resident;
    std::optional<unsigned> selected;
    std::shared_ptr<const Executable> batch_program;unsigned batch_slot=0;
    bool inside=false,sealed=false;
    Bytes tex_state,vertex_state,scope;
    std::map<unsigned,std::uint32_t> seen;
    for(std::size_t pos=0;pos<fifo.size();){
        const auto header_at=pos;const auto h=be(fifo,pos);pos+=4;
        const auto mode=h&0xe0030003u, count=(h>>18)&2047u, base=h&0x1ffcu;
        const bool fixed=mode==0x40000000u;
        if((mode!=0 && !fixed) || (h&0xe000u) || !count || count>(fifo.size()-pos)/4 ||
           (!fixed && base+4*(count-1)>0x1ffcu))fail("not a supported contiguous subchannel-zero packet");
        const auto data=pos;pos+=4*count;
        const auto arg=[&](unsigned i){return be(fifo,data+4*i);};
        const auto exactly=[&](unsigned m,unsigned n){return !fixed && base==m && count==n;};
        if(phase==Phase::code){
            if(fixed || base!=0xb80 || count%4 || count/4>vp_mov::Program::limit || loading+count/4>slots)
                fail("expected complete in-bounds increasing VP instruction packet");
            pending.assign(fifo.begin()+data,fifo.begin()+pos);
            phase=Phase::attributes;continue;
        }
        if(phase==Phase::attributes || phase==Phase::results || phase==Phase::timeout){
            if(phase==Phase::attributes){
                if(!exactly(0x1ff0,1)||arg(0)!=3)fail("expected ATTR0/1 input mask");
                phase=Phase::results;
            }else if(phase==Phase::results){
                if(!exactly(0x1ff4,1)||arg(0)!=0x4020)fail("expected TEX0 plus PSL1GHT point-size result bit");
                phase=Phase::timeout;
            }else{
                if(!exactly(0x1ef8,1)||arg(0)!=0x20ffff)fail("unsupported transform timeout/register group");
                const unsigned length=static_cast<unsigned>(pending.size()/16);
                for(const auto& [start,code]:resident){
                    const auto end=start+code->raw.size()/16;
                    if(start!=loading && loading<end && start<loading+length)fail("partial resident program overlap");
                }
                auto vp=vp_mov::Program::microcode(pending,vp_mov::Profile::finite_minmax);
                unsigned inputs=0;
                for(const auto& m:vp.moves()){
                    if(!m.src_temp)inputs|=1u<<m.src;
                    if(m.binary()&&!m.rhs.temp)inputs|=1u<<m.rhs.reg;
                }
                if(inputs!=3)fail("input mask inconsistent with fixture program");
                auto source=vp.fixture_vertex_glsl(); // includes static output and initialized-temp checks
                auto code=std::make_shared<const Executable>(Executable{std::move(pending),std::move(vp),std::move(source)});
                resident[loading]=std::move(code);selected=loading;phase=Phase::normal;
                ++plan.uploads;
            }
            continue;
        }
        if(base==0x1e9c){
            if(inside || !exactly(0x1e9c,2) || arg(0)!=arg(1) || arg(0)>=slots || plan.uploads>=max_uploads)
                fail("unsupported VP upload/start pair or upload limit");
            loading=arg(0);phase=Phase::code;continue;
        }
        if(base==0x1ea0){
            if(inside || !exactly(0x1ea0,1) || !resident.contains(arg(0)))fail("VP start is not a resident program boundary");
            selected=arg(0);continue;
        }
        for(unsigned j=0;j<count;j++){
            const auto m=base+(fixed?0:4*j),v=arg(j);
            if(texture_method(m)||vertex_method(m)){
                // Frozen resource binding preamble, except repeated zero cache invalidations.
                if(inside||sealed)fail("resource state changes outside immutable binding preamble");
                if(m!=0x1714 && !seen.emplace(m,v).second)fail("duplicate capture resource binding");
                if(m==0x1714 && v!=0)fail("unsupported vertex cache command");
                method(texture_method(m)?tex_state:vertex_state,m,v);continue;
            }
            if(m==0x1808 && v==5){
                if(inside||!selected)fail("BEGIN requires an installed vertex program");
                if(plan.draws.size()>=max_draws)fail("draw count limit");
                inside=true;sealed=true;scope.clear();batch_program.reset();
                method(scope,m,v);continue;
            }
            if(m==0x1814){
                if(!inside||batch_program||!selected||(v>>24)!=2)fail("expected one three-vertex batch inside scope");
                batch_slot=*selected;batch_program=resident.at(batch_slot); // actual program at DRAW_ARRAYS
                method(scope,m,v);continue;
            }
            if(m==0x1808 && !v){
                if(!inside||!batch_program)fail("END without complete draw");
                method(scope,m,v);
                Bytes replay=tex_state;replay.insert(replay.end(),vertex_state.begin(),vertex_state.end());
                replay.insert(replay.end(),scope.begin(),scope.end());
                auto draw=textured_ref::decode(replay,verts,tex);
                auto sw=check_vertices(draw,batch_program->vp);
                plan.draws.push_back({batch_slot,batch_program,std::move(draw),sw});
                inside=false;batch_program.reset();continue;
            }
            throw std::invalid_argument("unsupported method/packet at byte "+std::to_string(header_at));
        }
    }
    if(inside || phase!=Phase::normal || plan.draws.empty())fail("incomplete upload, draw, or empty stream");
    return plan;
}
}
