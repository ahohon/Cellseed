#include "bridge.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
using namespace cellseed;
using Bytes=std::vector<std::uint8_t>;
namespace {
Bytes read(const char* path){std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error("input open");return {std::istreambuf_iterator<char>(in),{}};}
std::uint32_t be(const Bytes& b,std::size_t n){return (std::uint32_t(b.at(n))<<24)|(std::uint32_t(b.at(n+1))<<16)|(std::uint32_t(b.at(n+2))<<8)|b.at(n+3);}
void put(Bytes& b,std::size_t n,std::uint32_t v){for(unsigned i=0;i<4;++i)b.at(n+i)=static_cast<std::uint8_t>(v>>(24-8*i));}
void write(const char* path,const Bytes& b){std::ofstream out(path,std::ios::binary);if(!out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size())))throw std::runtime_error("output write");}
void require(bool v){if(!v)throw std::runtime_error("original isolated POINTS state mismatch");}
}
int main(int argc,char** argv){
    try{
        const bool lines=argc==7&&std::string_view(argv[6])=="lines";const bool strip=argc==7&&std::string_view(argv[6])=="strip";const bool loop=argc==7&&std::string_view(argv[6])=="loop";const bool tri_strip=argc==7&&std::string_view(argv[6])=="tri-strip";const bool tri_fan=argc==7&&std::string_view(argv[6])=="tri-fan";const bool quad_strip=argc==7&&std::string_view(argv[6])=="quad-strip";const bool quads=argc==7&&std::string_view(argv[6])=="quads";const bool poly_points=argc==7&&std::string_view(argv[6])=="poly-points";const bool poly_line=argc==7&&std::string_view(argv[6])=="poly-line";const bool poly_stipple=argc==7&&std::string_view(argv[6])=="poly-stipple";const bool poly_fill=(argc==7&&std::string_view(argv[6])=="poly-fill")||poly_points||poly_line||poly_stipple;const bool tris=(argc==7&&std::string_view(argv[6])=="tris")||tri_strip||tri_fan||quad_strip||quads;require(argc==6||lines||strip||loop||tris||poly_fill);const unsigned count=poly_fill?6:tris?8:4;
        const auto fifo=read(argv[1]),frag_bytes=read(argv[2]),verts=read(argv[3]);
        const std::array<matrix_draw_ref::Window,2> windows={{{0xa8c000,frag_bytes},{0xa8c400,verts}}};
        const auto observed=matrix_draw_ref::inspect(fifo,windows);
        require(observed.pending_flip==0&&observed.draws.size()==14);
        const auto& d=observed.draws[poly_stipple?13:poly_line?12:poly_points?11:poly_fill?9:quads?8:quad_strip?7:tri_fan?6:tri_strip?5:tris?4:loop?3:strip?2:lines?1:0];
        require(d.primitive==(poly_fill?10u:quads?8u:quad_strip?9u:tri_fan?7u:tri_strip?6u:tris?5u:loop?3u:strip?4u:lines?2u:1u)&&d.batches.size()==1&&d.batches[0].start==(poly_stipple?102u:poly_line?96u:poly_points?90u:poly_fill?78u:quads?48u:quad_strip?40u:tri_fan?32u:tri_strip?24u:tris?16u:loop?12u:strip?8u:lines?4u:0u)&&d.batches[0].count==count);
        std::map<unsigned,std::uint32_t> state;
        for(auto w:d.deferred_state)state[w.method]=w.value;
        const auto get=[&](unsigned m){return state.at(m);};
        if(tris)for(const auto m:{0x1828u,0x182cu,0x147cu,0x1838u})require(!state.contains(m));
        if(poly_fill){require(!state.contains(0x1828u));if(poly_stipple)require(get(0x147c)==1);else require(!state.contains(0x147cu));require(get(0x182c)==(poly_line?0x1b01u:poly_points?0x1b00u:0x1b02u));if(poly_points||poly_line||poly_stipple)require(get(0x1838)==0);else require(!state.contains(0x1838u));}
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
        if(lines||strip||loop||tris||poly_fill){primitive.line_stipple=get(0x1db4);primitive.line_stipple_pattern=get(0x1db8);if(strip||loop||tris||poly_fill)primitive.line_width=get(0x3b8);if(loop||tris||poly_fill)primitive.line_smooth=get(0x3bc);if(poly_fill)primitive.back_polygon_mode=get(0x182c);if(poly_points||poly_line||poly_stipple)primitive.polygon_smooth=get(0x1838);}
        const auto stipple_state=[&]{if(poly_stipple){
            primitive.polygon_stipple=get(0x147c);std::array<std::uint32_t,32> rows{};
            for(unsigned i=0;i<32;++i){rows[i]=get(0x1480+i*4);require(rows[i]==(std::uint32_t(1)<<i));}
            primitive.polygon_stipple_pattern=rows;
        }};
        stipple_state();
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
        const auto renderer=poly_stipple?render_rsx_polygon_stipple:poly_line?render_rsx_polygon_line:poly_points?render_rsx_polygon_points:poly_fill?render_rsx_polygon_fill:quads?render_rsx_quads:quad_strip?render_rsx_quad_strip:tri_fan?render_rsx_triangle_fan:tri_strip?render_rsx_triangle_strip:tris?render_rsx_triangle_list:loop?render_rsx_smooth_line_loop:strip?render_rsx_wide_line_strip:lines?render_rsx_stippled_horizontal_lines:render_rsx_points;
        require(renderer(draw,color,depth));
        const auto good_color=color,good_depth=depth;
        // Re-run same actual scope at equal depth with different source
        // colors: original destination must not change.
        Bytes altered(colors.begin(),colors.end());altered[0]^=255;
        draw.attributes[3]=altered;
        require(renderer(draw,color,depth)&&color==good_color&&depth==good_depth);
        draw.attributes[3]=colors;
        if(tri_strip||tri_fan||quad_strip||quads||poly_fill){
            // Unlike list incomplete suffix, the eighth strip/fan/quad vertex
            // is consumed. Change only its RGB on fresh clear buffers.
            Bytes last(colors.begin(),colors.end());
            for(unsigned j=0;j<3;++j)last[(count-1)*d.color.stride+j]^=255;
            draw.attributes[3]=last;color=color_initial;depth=depth_initial;
            require(renderer(draw,color,depth)&&depth==good_depth);
            unsigned changed=0;
            for(std::size_t n=0;n<color.size();n+=4)if(be(color,n)!=be(good_color,n))++changed;
            require(changed==(poly_stipple?64u:poly_line?136u:poly_points?1u:poly_fill?2072u:quads?3456u:tri_fan?1976u:6891u));draw.attributes[3]=colors;
            // The previous reference callback is not widened to accept
            // this new distinct guest draw packet/profile.
            color=color_initial;depth=depth_initial;
            require(!render_rsx_triangle_list(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(tri_fan||quad_strip||quads||poly_fill)require(!render_rsx_triangle_strip(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(quad_strip||quads||poly_fill)require(!render_rsx_triangle_fan(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(quads||poly_fill)require(!render_rsx_quad_strip(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(poly_fill)require(!render_rsx_quads(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(poly_points||poly_line||poly_stipple)require(!render_rsx_polygon_fill(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(poly_line||poly_stipple)require(!render_rsx_polygon_points(draw,color,depth)&&color==color_initial&&depth==depth_initial);
            if(poly_stipple)require(!render_rsx_polygon_line(draw,color,depth)&&color==color_initial&&depth==depth_initial);
        }else if(tris){
            // Incomplete suffix must not form a triangle. Change both
            // ignored vertex colors and render on fresh clear buffers.
            Bytes suffix(colors.begin(),colors.end());
            for(unsigned i=6;i<8;++i)for(unsigned j=0;j<4;++j)suffix[i*d.color.stride+j]^=255;
            draw.attributes[3]=suffix;color=color_initial;depth=depth_initial;
            require(renderer(draw,color,depth)&&color==good_color&&depth==good_depth);
            draw.attributes[3]=colors;
        }
        if(poly_stipple){
            // Every masked-off pixel, including the interior of the
            // hexagon, must preserve arbitrary caller bytes and depth.
            // Every accepted pixel keeps the old stencil byte exactly.
            constexpr std::uint32_t old_color=0x12345678u,old_depth=0xffffff5au;
            for(std::size_t n=0;n<color.size();n+=4){put(color,n,old_color);put(depth,n,old_depth);}
            require(renderer(draw,color,depth));unsigned writes=0,unchanged=0;
            for(std::size_t n=0;n<color.size();n+=4){
                if(be(good_depth,n)==0){require(be(color,n)==be(good_color,n)&&be(depth,n)==0x5a);++writes;}
                else{require(be(color,n)==old_color&&be(depth,n)==old_depth);++unchanged;}
            }
            require(writes==782&&unchanged==920818);
            std::cout<<"stipple sentinel control: 782 stencil-preserving writes, 920818 unchanged color/depth pairs\n";
        }
        // Rejected large-profile mutations leave private targets
        // unchanged, including a late invalid point and an ambiguous tie.
        for(unsigned mode=0;mode<(poly_stipple?28u:poly_line?24u:poly_points?23u:poly_fill?21u:quads?17u:quad_strip?16u:tri_fan?15u:tri_strip?14u:tris?12u:loop?8u:strip?7u:lines?6u:3u);++mode){
            color=color_initial;depth=depth_initial;
            auto modified_draw=draw;auto bad_position=Bytes(position.begin(),position.end());auto bad_color=Bytes(colors.begin(),colors.end());
            if(mode==0)primitive.point_size=0x40400000;
            if(mode==1)clear.scissor_h=0x10010000;
            if(mode==2){put(bad_position,(count-1)*d.position.stride,0x3e051eb8);modified_draw.attributes[0]=bad_position;}
            if(mode==3){if(strip||loop||tris||poly_fill)primitive.line_width=32;else primitive.line_stipple_pattern=0x12340004;}
            if(mode==4)primitive.line_smooth=loop?0:1;
            if(mode==5){put(bad_position,3*d.position.stride+4,0xbf000000);modified_draw.attributes[0]=bad_position;}
            if(mode==6)primitive.line_stipple=1;
            if(mode==7){if(tris||poly_fill){put(bad_position,(count-1)*d.position.stride,0x7fc00000);modified_draw.attributes[0]=bad_position;}
                else{bad_color[3*d.color.stride+3]=255;modified_draw.attributes[3]=bad_color;}}
            if(mode==8)primitive.polygon_smooth=1;
            if(mode==9)modified_draw.count=poly_fill?4u:6u;
            if(mode==10)primitive.back_polygon_mode=poly_line?0x1b02u:0x1b01u;
            if(mode==11)primitive.front_polygon_mode=0x1b00;
            if(mode==12)modified_draw.count=7;
            if(mode==13)modified_draw.first=16;
            if(mode==14)modified_draw.first=24;
            if(mode==15)modified_draw.first=32;
            if(mode==16)modified_draw.first=40;
            if(mode==17)primitive.back_polygon_mode.reset();
            if(mode==18)primitive.polygon_stipple=poly_stipple?0:1;
            if(mode==19)modified_draw.first=48;
            if(mode==20){const auto off=(count-1)*d.position.stride;
                put(bad_position,off,be(bad_position,off)+16u);modified_draw.attributes[0]=bad_position;}
            if(mode==21)modified_draw.first=78;
            if(mode==22)primitive.polygon_smooth.reset();
            if(mode==23)modified_draw.first=90;
            if(mode==24)modified_draw.first=96;
            if(mode==25)primitive.polygon_stipple_pattern.reset();
            if(mode==26)(*primitive.polygon_stipple_pattern)[31]^=1u;
            if(mode==27)primitive.polygon_stipple.reset();
            require(!renderer(modified_draw,color,depth)&&color==color_initial&&depth==depth_initial);
            primitive.point_size=get(0x1ee0);primitive.polygon_smooth.reset();primitive.polygon_stipple.reset();primitive.polygon_stipple_pattern.reset();primitive.front_polygon_mode.reset();primitive.back_polygon_mode.reset();clear=RsxClearState{};if(lines||strip||loop||tris||poly_fill){primitive.line_stipple=get(0x1db4);primitive.line_stipple_pattern=get(0x1db8);primitive.line_smooth.reset();if(strip||loop||tris||poly_fill)primitive.line_width=get(0x3b8);if(loop||tris||poly_fill)primitive.line_smooth=get(0x3bc);if(poly_fill)primitive.back_polygon_mode=get(0x182c);if(poly_points||poly_line||poly_stipple)primitive.polygon_smooth=get(0x1838); }stipple_state();
        }
        write(argv[4],good_color);write(argv[5],good_depth);
        std::cout<<"actual published "<<(poly_stipple?"BACK FILL STIPPLE POLYGON":poly_line?"BACK LINE POLYGON":poly_points?"BACK POINT POLYGON":poly_fill?"BACK FILL POLYGON":quads?"QUADS":quad_strip?"QUAD_STRIP":tri_fan?"TRIANGLE_FAN":tri_strip?"TRIANGLE_STRIP":tris?"TRIANGLES":loop?"smooth LINE_LOOP":strip?"wide LINE_STRIP":lines?"stippled LINES":"first POINTS")<<" CPU private target, 1280x720, "<<count<<" source verts, equal-depth witness blocked, "<<(poly_stipple?28:poly_line?24:poly_points?23:poly_fill?21:quads?17:quad_strip?16:tri_fan?15:tri_strip?14:tris?12:loop?8:strip?7:lines?6:3)<<" unsupported mutations rolled back; "<<(poly_stipple?"sixth vertex color control changed 64 pixels; triangle/quad/fill/point/line callbacks reject unchanged; ":poly_line?"sixth vertex color control changed 136 pixels; triangle/quad/fill/point callbacks reject unchanged; ":poly_points?"sixth vertex color control changed 1 pixel; triangle/quad/fill callbacks reject unchanged; ":poly_fill?"sixth vertex color control changed 2072 pixels; triangle/quad callbacks reject unchanged; ":quads?"eighth vertex color control changed 3456 pixels; list/strip/fan/quad-strip callback rejection unchanged; ":quad_strip?"eighth vertex color control changed 6891 pixels; list/strip/fan callback rejection unchanged; ":tri_fan?"eighth vertex color control changed 1976 pixels; list and strip callback rejection unchanged; ":tri_strip?"eighth vertex color control changed 6891 pixels; list callback rejection unchanged; ":tris?"incomplete suffix color control unchanged; ":"")<<"no guest GET/flip\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
