#include "bridge.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <source_location>
using namespace cellseed;
using Bytes=std::vector<std::uint8_t>;
namespace {
Bytes read(const char* path){std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("input open");return {std::istreambuf_iterator<char>(in),{}};}
std::uint32_t be(const Bytes& b,std::size_t n){return (std::uint32_t(b.at(n))<<24)|(std::uint32_t(b.at(n+1))<<16)|(std::uint32_t(b.at(n+2))<<8)|b.at(n+3);}
void put(Bytes& b,std::size_t n,std::uint32_t v){for(unsigned i=0;i<4;++i)b.at(n+i)=static_cast<std::uint8_t>(v>>(24-8*i));}
void write(const char* path,const Bytes& b){std::ofstream out(path,std::ios::binary);if(!out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size())))throw std::runtime_error("output write");}
void require(bool v,const std::source_location where=std::source_location::current()){if(!v)throw std::runtime_error("experimental polygon proof invariant at line "+std::to_string(where.line()));}
}
int main(int argc,char** argv){
    try{
        const bool opaque=argc==7&&std::string_view(argv[6])=="--opaque";require(argc==6||opaque);
        constexpr unsigned count=6;
        const auto fifo=read(argv[1]),frag_bytes=read(argv[2]),verts=read(argv[3]);
        const std::array<matrix_draw_ref::Window,2> windows={{{0xa8c000,frag_bytes},{0xa8c400,verts}}};
        const auto observed=matrix_draw_ref::inspect(fifo,windows);
        require(observed.pending_flip==0&&observed.draws.size()==14);
        const auto& d=observed.draws[10];
        require(d.primitive==10&&d.batches.size()==1&&d.batches[0].start==84&&d.batches[0].count==count);
        std::map<unsigned,std::uint32_t> state;
        for(auto w:d.deferred_state)state[w.method]=w.value;
        const auto get=[&](unsigned m){return state.at(m);};
        require(!state.contains(0x1828u)&&!state.contains(0x147cu)&&get(0x182c)==0x1b02u&&get(0x1838)==1);
        RsxRasterState raster;
        raster.color_mask=get(0x324);raster.mrt_mask=get(0x370);raster.viewport_horizontal=get(0xa00);raster.viewport_vertical=get(0xa04);
        raster.clip_min=get(0x394);raster.clip_max=get(0x398);raster.clear_color=get(0x1d90);raster.depth_test=get(0xa74);raster.depth_func=get(0xa6c);
        for(unsigned i=0;i<8;++i)raster.viewport_transform[i]=get(0xa20+i*4);
        RsxTransformState transform;transform.start=0;
        require(d.vp_code.size()==80);transform.load=static_cast<unsigned>(d.vp_code.size()/16);
        for(unsigned i=0;i<5;++i){
            RsxTransformState::Instruction inst{};
            for(unsigned j=0;j<4;++j)inst[j]=be(d.vp_code,i*16+j*4);
            transform.program[i]=inst;
        }
        RsxShaderParameters parameters;parameters.input_mask=d.input_mask;parameters.output_mask=d.result_mask;
        parameters.requested_timeout=d.transform_timeout;parameters.constant_load=d.matrix.first;
        for(unsigned i=0;i<4;++i){
            RsxShaderParameters::Constant row{};
            for(unsigned j=0;j<4;++j)row[j]=d.matrix.words[4*i+j];
            parameters.constants[d.matrix.first+i]=row;
        }
        RsxVertexArrays arrays;
        arrays.attributes[0]={(d.position.stride<<8)|(d.position.components<<4)|d.position.type,d.position.offset,12,d.position.stride,4,d.batches[0].start+count};
        arrays.attributes[3]={(d.color.stride<<8)|(d.color.components<<4)|d.color.type,d.color.offset,4,d.color.stride,1,d.batches[0].start+count};
        RsxFragmentBinding fragment;fragment.address=d.fp_address|1u;fragment.local_offset=d.fp_address;fragment.control=d.fp_control;
        RsxSurfaceState surface;
        const unsigned dma[]={0x194,0x18c,0x1b4,0x1b8,0x198},
            pitch[]={0x20c,0x21c,0x280,0x284,0x22c},off[]={0x210,0x218,0x288,0x28c,0x214};
        for(unsigned i=0;i<5;++i){surface.dma[i]=get(dma[i]);surface.pitch[i]=get(pitch[i]);surface.offset[i]=get(off[i]);}
        surface.format=get(0x208);surface.target=get(0x220);surface.clip_h=get(0x200);surface.clip_v=get(0x204);
        surface.window_offset=get(0x2b8);surface.shader_window=get(0x1d88);
        surface.width=*surface.clip_h>>16;surface.height=*surface.clip_v>>16;
        surface.color_span=*surface.pitch[0]*(surface.height-1)+surface.width*4;
        surface.depth_span=*surface.pitch[4]*(surface.height-1)+surface.width*4;
        surface.complete=true; // isolated snapshot; live validated by companion GCM
        require(surface.width==1280&&surface.height==720&&surface.color_span==3686400&&surface.depth_span==3686400);
        RsxClearState clear; // same scoped reference reset as existing GCM
        RsxPrimitiveState primitive;primitive.point_size=get(0x1ee0);
        primitive.line_stipple=get(0x1db4);primitive.line_stipple_pattern=get(0x1db8);primitive.line_width=get(0x3b8);primitive.line_smooth=get(0x3bc);primitive.back_polygon_mode=get(0x182c);primitive.polygon_smooth=get(0x1838);
        require(get(0x1d94)==0xf1&&raster.clear_color==0x40404040u);
        // Original staged clear requests color + depth, no stencil mask;
        // use known reference initial stencil=0, clear-depth reset 1.
        Bytes color(surface.color_span),depth(surface.depth_span);
        std::fill(color.begin(),color.end(),std::uint8_t(64));
        for(std::size_t i=0;i<depth.size();i+=4)put(depth,i,clear.zstencil);
        const auto color_initial=color,depth_initial=depth;
        RsxPointDraw draw{raster,transform,parameters,arrays,fragment,surface,clear,primitive,d.batches[0].start,count,{},frag_bytes};
        auto position=std::span<const std::uint8_t>(verts).subspan(d.position.offset-0xa8c400+d.batches[0].start*d.position.stride,(count-1)*d.position.stride+12);
        auto colors=std::span<const std::uint8_t>(verts).subspan(d.color.offset-0xa8c400+d.batches[0].start*d.color.stride,(count-1)*d.color.stride+4);
        draw.attributes[0]=position;draw.attributes[3]=colors;
        // Original guest alpha is zero; optional test-only opaque input
        // witnesses coverage alpha, not original guest output.
        Bytes source(colors.begin(),colors.end());
        for(unsigned i=0;i<count;++i){require(source[i*d.color.stride+3]==0);if(opaque)source[i*d.color.stride+3]=255;}
        draw.attributes[3]=source;
        require(!render_rsx_polygon_fill(draw,color,depth)&&color==color_initial&&depth==depth_initial);
        require(!render_rsx_polygon_points(draw,color,depth)&&color==color_initial&&depth==depth_initial);
        require(!render_rsx_polygon_line(draw,color,depth)&&color==color_initial&&depth==depth_initial);
        require(!render_rsx_polygon_stipple(draw,color,depth)&&color==color_initial&&depth==depth_initial);
        const auto renderer=render_rsx_polygon_smooth_experimental;
        require(renderer(draw,color,depth));
        const auto good_color=color,good_depth=depth;
        unsigned writes=0,partial=0,covered_zero_alpha=0;
        for(std::size_t n=0;n<color.size();n+=4){
            if(be(depth,n)==0){++writes;const auto alpha=color[n];partial+=alpha>0&&alpha<255;covered_zero_alpha+=alpha==0;}
            else require(be(depth,n)==0xffffff00u&&be(color,n)==0x40404040u);
        }
        require(writes==25064);
        require(opaque?(partial==344&&covered_zero_alpha==8):(partial==0&&covered_zero_alpha==writes));
        // Equal-depth changes must be blocked and stencil retained in a
        // fresh sentinel target. The experiment still never writes guest memory.
        Bytes altered=source;altered[0]^=255;draw.attributes[3]=altered;
        require(renderer(draw,color,depth)&&color==good_color&&depth==good_depth);
        draw.attributes[3]=source;
        for(std::size_t n=0;n<color.size();n+=4){put(color,n,0x12345678u);put(depth,n,0xffffff5au);}
        require(renderer(draw,color,depth));
        for(std::size_t n=0;n<color.size();n+=4){
            if(be(good_depth,n)==0)require(be(color,n)==be(good_color,n)&&be(depth,n)==0x5a);
            else require(be(color,n)==0x12345678u&&be(depth,n)==0xffffff5au);
        }
        for(unsigned mode=0;mode<15;++mode){
            color=color_initial;depth=depth_initial;auto modified=draw;auto bad_position=Bytes(position.begin(),position.end());
            if(mode==0)primitive.polygon_smooth=0;
            if(mode==1)primitive.polygon_smooth.reset();
            if(mode==2)primitive.back_polygon_mode=0x1b00u;
            if(mode==3)primitive.back_polygon_mode.reset();
            if(mode==4)primitive.polygon_stipple=1;
            if(mode==5)primitive.line_smooth=1;
            if(mode==6)primitive.line_width=32;
            if(mode==7)primitive.point_size=0x40400000;
            if(mode==8)modified.first=78;
            if(mode==9)modified.first=90;
            if(mode==10)modified.count=4;
            if(mode==11){put(bad_position,5*d.position.stride,0x7fc00000);modified.attributes[0]=bad_position;}
            if(mode==12){const auto off=5*d.position.stride;put(bad_position,off,be(bad_position,off)+16u);modified.attributes[0]=bad_position;}
            if(mode==13){put(bad_position,3*d.position.stride+4,0xbf000000);modified.attributes[0]=bad_position;}
            if(mode==14)clear.scissor_h=0x10010000;
            require(!renderer(modified,color,depth)&&color==color_initial&&depth==depth_initial);
            primitive.polygon_smooth=get(0x1838);primitive.back_polygon_mode=get(0x182c);primitive.polygon_stipple.reset();primitive.line_smooth=get(0x3bc);primitive.line_width=get(0x3b8);primitive.point_size=get(0x1ee0);clear=RsxClearState{};
        }
        write(argv[4],good_color);write(argv[5],good_depth);
        std::cout<<"EXPERIMENTAL ideal smooth polygon scope10 only, opaque witness="<<opaque<<", "<<writes<<" positive-area writes, "<<partial<<" fractional-alpha bytes, "<<covered_zero_alpha<<" covered zero-alpha bytes, equal-depth witness blocked, stencil/masked sentinel exact, 15 atomic rejects, prior exact callbacks refuse; no physical RSX oracle/GET/flip\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
