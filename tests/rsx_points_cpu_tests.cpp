#include "cellseed/rsx_points_cpu.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <vector>
using namespace cellseed;
namespace {
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr unsigned W=16,H=16,CP=128,ZP=64;
constexpr std::uint32_t BG=0x40404040u;
using Bytes=std::vector<std::uint8_t>;
std::uint32_t bits(float f){return std::bit_cast<std::uint32_t>(f);}
void put(Bytes& b,std::size_t n,std::uint32_t v){for(unsigned i=0;i<4;++i)b[n+i]=static_cast<std::uint8_t>(v>>(24-8*i));}
std::uint32_t get(const Bytes& b,std::size_t n){return (std::uint32_t(b[n])<<24)|(std::uint32_t(b[n+1])<<16)|(std::uint32_t(b[n+2])<<8)|b[n+3];}
struct Fixture{
    RsxRasterState raster;RsxTransformState transform;RsxShaderParameters parameters;
    RsxVertexArrays arrays;RsxFragmentBinding fragment;RsxSurfaceState surface;
    RsxClearState clear;RsxPrimitiveState primitive;
    Bytes position=Bytes(3*24+12,0xcd),color=Bytes(3*8+4,0xcd),
          color_target=Bytes((H-1)*CP+4*W,0xa5),depth_target=Bytes(H*ZP,0x5a);
    // Owned matrix.vcg compiler output in vp-mov-reference/matrix.hex,
    // unrelated to the original public primitives ELF.
    std::array<std::uint8_t,16> fp={0x3e,0x01,0x01,0x00,0xc8,0x01,0x1c,0x9d,0xc8,0,0,1,0xc8,0,0x3f,0xe1};
    std::array<std::array<unsigned,2>,4> centers={{{3,4},{10,4},{3,11},{10,11}}};
    std::array<std::uint32_t,4> argb={0xff1127c9,0x97ff0700,0x0080ff01,0xffff00ff};
    Fixture(){
        raster.color_mask=0x01010101;raster.mrt_mask=0;
        raster.viewport_horizontal=W<<16;raster.viewport_vertical=H<<16;
        raster.clip_min=0;raster.clip_max=bits(1);raster.depth_test=1;raster.depth_func=0x201;
        raster.viewport_transform={bits(8),bits(8),bits(.5f),0,bits(8),bits(-8),bits(.5f),0};
        transform.load=5;transform.start=0;
        transform.program[0]=RsxTransformState::Instruction{0x401f9c6c,0x01c0000d,0x8186c083,0x60411f80};
        transform.program[1]=RsxTransformState::Instruction{0x401f9c6c,0x01c0100d,0x8186c083,0x60409f80};
        transform.program[2]=RsxTransformState::Instruction{0x401f9c6c,0x01c0200d,0x8186c083,0x60405f80};
        transform.program[3]=RsxTransformState::Instruction{0x401f9c6c,0x01c0300d,0x8186c083,0x60403f80};
        transform.program[4]=RsxTransformState::Instruction{0x401f9c6c,0x0040030d,0x8106c083,0x6041ff85};
        parameters.input_mask=9;parameters.output_mask=0x21;parameters.requested_timeout=0x20ffff;parameters.constant_load=0;
        for(unsigned i=0;i<4;++i){RsxShaderParameters::Constant row{};row[i]=bits(1);parameters.constants[i]=row;}
        arrays.attributes[0]={0x1832,0x4000,12,24,4,8};
        arrays.attributes[3]={0x0844,0x5000,4,8,1,8};
        fragment.address=0x6001;fragment.local_offset=0x6000;fragment.control=0x02000440;
        surface.dma.fill(0xfeed0000);surface.pitch={CP,64,64,64,ZP};surface.offset={0x8000,0,0,0,0xa000};
        surface.format=0x04040148;surface.target=1;surface.clip_h=W<<16;surface.clip_v=H<<16;
        surface.window_offset=0;surface.shader_window=0x1000|H;
        surface.width=W;surface.height=H;surface.color_span=static_cast<std::uint32_t>(color_target.size());
        surface.depth_span=static_cast<std::uint32_t>(depth_target.size());surface.complete=true;
        primitive.point_size=bits(3);clear.scissor_h=W<<16;clear.scissor_v=H<<16;
        for(unsigned i=0;i<4;++i) {
            move(i,centers[i][0],centers[i][1]);
            auto c=argb[i];const auto n=i*8;
            color[n]=static_cast<std::uint8_t>(c>>16);color[n+1]=static_cast<std::uint8_t>(c>>8);
            color[n+2]=static_cast<std::uint8_t>(c);color[n+3]=static_cast<std::uint8_t>(c>>24);
        }
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
            put(color_target,y*CP+x*4,BG);put(depth_target,y*ZP+x*4,0xffffff00u|((x+3*y)&255u));
        }
    }
    void move(unsigned i,unsigned x,unsigned y){
        centers[i]={x,y};
        put(position,i*24,bits((float(x)+.5f)/8-1));
        put(position,i*24+4,bits(1-(float(y)+.5f)/8));put(position,i*24+8,bits(-1));
    }
    RsxPointDraw draw(unsigned first=1,unsigned count=4) const {
        RsxPointDraw d{raster,transform,parameters,arrays,fragment,surface,clear,primitive,first,count,{},fp};
        d.attributes[0]=std::span<const std::uint8_t>(position).first((count-1)*24+12);
        d.attributes[3]=std::span<const std::uint8_t>(color).first((count-1)*8+4);
        return d;
    }
    void oracle(unsigned count=4,unsigned radius=1,unsigned sx=0,unsigned sy=0,unsigned sw=W,unsigned sh=H,int shift=0){
        auto expected_color=color_target,expected_depth=depth_target;
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
            // Iterate every destination pixel independently, selecting the
            // earliest containing source point when depth passes.
            if(x<sx||x>=sx+sw||y<sy||y>=sy+sh||!(get(expected_depth,y*ZP+x*4)>>8))continue;
            for(unsigned i=0;i<count;++i){
                const int dx=static_cast<int>(x)-static_cast<int>(centers[i][0])-shift,
                          dy=static_cast<int>(y)-static_cast<int>(centers[i][1]);
                if(std::abs(dx)<=static_cast<int>(radius)&&std::abs(dy)<=static_cast<int>(radius)){
                    put(expected_color,y*CP+x*4,argb[i]);
                    put(expected_depth,y*ZP+x*4,get(expected_depth,y*ZP+x*4)&255u);break;
                }
            }
        }
        CHECK(render_rsx_points(draw(1,count),color_target,depth_target));
        CHECK(color_target==expected_color);CHECK(depth_target==expected_depth);
    }
};
}
int main(int argc,char** argv){
    CHECK(argc==1||argc==3);
    {Fixture f;f.oracle();unsigned count=0;for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)count+=get(f.color_target,y*CP+x*4)!=BG;CHECK(count==36);
     if(argc==3){std::ofstream c(argv[1],std::ios::binary),z(argv[2],std::ios::binary);
        CHECK(c.write(reinterpret_cast<const char*>(f.color_target.data()),static_cast<std::streamsize>(f.color_target.size())));
        CHECK(z.write(reinterpret_cast<const char*>(f.depth_target.data()),static_cast<std::streamsize>(f.depth_target.size())));}}

    {Fixture f;f.move(1,4,4);f.move(2,1,1);f.primitive.point_size=bits(5);f.clear.scissor_h=(12<<16)|2;f.clear.scissor_v=(13<<16)|1;put(f.depth_target,4*ZP+3*4,0x000000b5);f.oracle(4,2,2,1,12,13);}
    {Fixture f;f.primitive.point_size=bits(1);f.parameters.constants[0]->at(3)=bits(.125f);f.oracle(4,0,0,0,W,H,1);}
    // All negative cases preserve private target bytes, including late
    // invalid fourth vertex after three valid vertices.
    unsigned rejected=0;
    for(unsigned mode=0;mode<20;++mode){
        Fixture f;auto d=f.draw();auto c=f.color_target,z=f.depth_target;
        switch(mode){
        case 0:f.raster.color_mask=0;break;case 1:f.clear.depth_mask=0;break;
        case 2:f.primitive.point_size=bits(2);break;case 3:f.primitive.line_smooth=1;break;
        case 4:f.parameters.constants[3].reset();break;case 5:f.transform.program[4].reset();break;
        case 6:f.fp[0]^=1;break;case 7:f.arrays.attributes[0].offset=0x8000;break;
        case 8:d.attributes[0]=d.attributes[0].first(d.attributes[0].size()-1);break;
        case 9:f.clear.scissor_h=(17<<16);break;case 10:f.surface.width=65;break;
        case 11:f.raster.viewport_transform[5]=bits(8);break;case 12:d.count=0;break;
        case 13:d.first=0xffffff;break;case 14:f.transform.program[0]->at(1)^=0x00800000u;break;
        case 15:f.fragment.control=0;break;case 16:put(f.position,3*24,bits(.1f));break;
        case 17:put(f.position,3*24+8,bits(0));break;case 18:put(f.position,3*24+4,0x7fc00000);break;
        case 19:d.attributes[7]=d.attributes[3];break;
        }
        CHECK(!render_rsx_points(d,f.color_target,f.depth_target));CHECK(f.color_target==c&&f.depth_target==z);++rejected;
    }
    std::cout<<"bounded private POINTS renderer: three exact color/depth/padding oracles, "<<rejected<<" unsupported inputs reject unchanged, "<<checks<<" checks\n";
}
