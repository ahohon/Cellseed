#include "bridge.hpp"
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
namespace {
matrix_draw_ref::Bytes read(const char*name,std::size_t limit){
    std::ifstream in(name,std::ios::binary);if(!in)throw std::runtime_error("cannot open capture");
    matrix_draw_ref::Bytes b(limit+1);in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size()));
    const auto n=in.gcount();if(in.bad()||n<1||static_cast<std::size_t>(n)>limit)throw std::runtime_error("capture outside size limit");
    b.resize(static_cast<std::size_t>(n));return b;
}
unsigned hex(std::string_view s){if(s.starts_with("0x"))s.remove_prefix(2);unsigned x=0;auto r=std::from_chars(s.data(),s.data()+s.size(),x,16);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size())throw std::invalid_argument("expected hex local offset");return x;}
void print(const vp_mov::Register&r){std::cout<<std::hex<<std::setfill('0');for(auto x:r.bits)std::cout<<' '<<std::setw(8)<<x;std::cout<<std::dec;}
}
int main(int argc,char**argv){
    try{
        if(argc!=7||(std::string_view(argv[1])!="--unpublished"&&std::string_view(argv[1])!="--published"))throw std::invalid_argument("usage: inspect --unpublished|--published FIFO FP_BASE FP_WINDOW VERT_BASE VERT_WINDOW");
        const bool published=std::string_view(argv[1])=="--published";
        const auto fifo=read(argv[2],65536),fp=read(argv[4],1<<20),verts=read(argv[6],16<<20);
        const std::array<matrix_draw_ref::Window,2> mem={{{hex(argv[3]),fp},{hex(argv[5]),verts}}};
        const auto result=matrix_draw_ref::inspect(fifo,mem);
        std::cout<<(published?"PUBLISHED (caller provenance, not consumed)":"UNPUBLISHED")<<" inspection only: no graphics commands executed, no GET/PUT, no framebuffer/flip completion.\n";
        std::cout<<"packets="<<result.packets<<" draws="<<result.draws.size()<<" deferred_writes="<<result.deferred_writes.size()<<'\n';
        unsigned total=0;
        for(unsigned i=0;i<result.draws.size();++i){const auto& d=result.draws[i];
            std::cout<<"draw="<<i<<" primitive="<<d.primitive<<" begin="<<d.begin_byte<<" end="<<d.end_byte<<" vertices="<<d.vertices.size()<<" deferred="<<d.deferred_state.size()<<" constants="<<d.matrix.first<<" input_mask=0x"<<std::hex<<d.input_mask<<" result_mask=0x"<<d.result_mask<<" fp=0x"<<d.fp_address<<" fp_control=0x"<<d.fp_control<<std::dec<<" p_offset="<<d.position.offset<<" p_stride="<<d.position.stride<<" c_offset="<<d.color.offset<<" c_stride="<<d.color.stride<<'\n';
            for(const auto&b:d.batches)std::cout<<" batch "<<b.start<<' '<<b.count<<'\n';
            for(const auto&v:d.vertices){std::cout<<" vertex "<<v.index<<" input";print(v.position_input);std::cout<<" color_in";print(v.color_input);std::cout<<" clip";print(v.clip_position);std::cout<<" col";print(v.color_output);std::cout<<'\n';++total;}
        }
        std::cout<<"inspected_vertices="<<total<<" complete_render=0";
        if(result.pending_flip)std::cout<<" pending_flip="<<*result.pending_flip;
        std::cout<<'\n';
        return 0;
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
