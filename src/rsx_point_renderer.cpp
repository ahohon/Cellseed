#include "cellseed/rsx_points_cpu.hpp"
#include "cellseed/lv2.hpp"
#include "../vp-mov-reference/vp.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace cellseed {
namespace {
constexpr std::array<std::uint8_t,16> identity_fp={
    0x3e,0x01,0x01,0x00,0xc8,0x01,0x1c,0x9d,0xc8,0,0,1,0xc8,0,0x3f,0xe1
};
std::uint32_t be(std::span<const std::uint8_t> b,std::size_t n) noexcept {
    return (std::uint32_t(b[n])<<24)|(std::uint32_t(b[n+1])<<16)|
           (std::uint32_t(b[n+2])<<8)|b[n+3];
}
void put(std::span<std::uint8_t> b,std::size_t n,std::uint32_t w) noexcept {
    for(unsigned i=0;i<4;++i)b[n+i]=static_cast<std::uint8_t>(w>>(24-8*i));
}
float f32(std::uint32_t raw) noexcept {return std::bit_cast<float>(raw);}
std::uint32_t bits(float f) noexcept {return std::bit_cast<std::uint32_t>(f);}
bool overlaps(std::uint64_t a,std::uint64_t n,std::uint64_t b,std::uint64_t m) noexcept {
    return a<b+m && b<a+n;
}
bool byte_lane(float f,unsigned& byte) noexcept {
    if(!std::isfinite(f)||f<0||f>1)return false;
    const auto n=static_cast<unsigned>(std::floor(double(f)*255.0+0.5));
    // Only exact decoded UNORM8 output values, not general quantization.
    if(n>255||f!=static_cast<float>(double(n)/255.0))return false;
    byte=n;return true;
}
bool valid_binding(const RsxVertexArrayBinding& b,unsigned type,unsigned components,
                   unsigned bytes,unsigned alignment,std::uint32_t first,std::uint32_t count,
                   std::span<const std::uint8_t> data) noexcept {
    if(!b.format||!b.offset||b.stride<bytes||b.stride>255||b.stride%alignment||
       b.element_bytes!=bytes||b.alignment!=alignment||(*b.offset%alignment)||
       *b.offset>=Memory::rsx_local_limit||first>b.capacity||count>b.capacity-first)return false;
    if(*b.format!=((b.stride<<8)|(components<<4)|type))return false;
    return data.size()==std::size_t(count-1)*b.stride+bytes;
}
}
namespace {
enum class PrivateTopology { points, stippled_horizontal_lines, wide_line_strip, smooth_line_loop, triangle_list, owned_triangle_list, owned_texture_list, triangle_strip, triangle_fan, quad_strip, quads, polygon_fill, polygon_points, polygon_line, polygon_stipple, experimental_polygon_smooth };
bool render_private(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                    std::span<std::uint8_t> depth_be,PrivateTopology topology) noexcept {
    try {
        const auto& s=d.surface;const auto& r=d.raster;const auto& p=d.parameters;
        // Narrow second host-reference profile: the published primitives
        // first scope's exact surface geometry and point-size setup.
        // Do not change the original owned small-target subpixel guard.
        const bool lines=topology==PrivateTopology::stippled_horizontal_lines;
        const bool strip=topology==PrivateTopology::wide_line_strip;
        const bool loop=topology==PrivateTopology::smooth_line_loop;
        const bool tri_strip=topology==PrivateTopology::triangle_strip;
        const bool tri_fan=topology==PrivateTopology::triangle_fan;
        const bool quad_strip=topology==PrivateTopology::quad_strip;
        const bool quads=topology==PrivateTopology::quads;
        const bool poly_fill=topology==PrivateTopology::polygon_fill;
        const bool poly_points=topology==PrivateTopology::polygon_points;
        const bool poly_line=topology==PrivateTopology::polygon_line;
        const bool poly_stipple=topology==PrivateTopology::polygon_stipple;
        const bool poly_smooth_experimental=topology==PrivateTopology::experimental_polygon_smooth;
        const bool poly=poly_fill||poly_points||poly_line||poly_stipple||poly_smooth_experimental;
        const bool owned_tex=topology==PrivateTopology::owned_texture_list;
        const bool owned_tri=topology==PrivateTopology::owned_triangle_list||owned_tex;
        const bool tris=topology==PrivateTopology::triangle_list||tri_strip||tri_fan||quad_strip||quads;
        const bool large=s.width==1280&&s.height==720&&s.pitch[0]==5120&&s.pitch[4]==5120&&
                         s.offset[0]==(d.second_original_buffer?0x384000u:0u)&&s.offset[4]==0x708000u&&d.count==(poly?6u:tris?8u:4u)&&
                         (lines?d.first==4&&d.primitive.point_size==bits(1):
                          strip?d.first==8&&d.primitive.point_size==bits(1):
                          loop?d.first==12&&d.primitive.point_size==bits(1):
                          poly?d.first==(poly_stipple?102u:poly_line?96u:poly_points?90u:poly_smooth_experimental?84u:78u)&&d.primitive.point_size==bits(1):
                          tris?d.first==(quads?48u:quad_strip?40u:tri_fan?32u:tri_strip?24u:16u)&&d.primitive.point_size==bits(1):d.first==0&&d.primitive.point_size==bits(5));
        if(d.second_original_buffer && !large)return false;
        if(owned_tri && (large || d.count!=3 || d.primitive.point_size!=bits(1) ||
           d.primitive.front_polygon_mode || d.primitive.back_polygon_mode))return false;
        if(lines&&(!large||d.primitive.line_width.value_or(8)!=8||
                   d.primitive.line_stipple!=1||d.primitive.line_stipple_pattern!=0x12340003u))return false;
        if(strip&&(!large||d.primitive.line_width!=40||d.primitive.line_stipple!=0))return false;
        if(loop&&(!large||d.primitive.line_width!=8||d.primitive.line_stipple!=0||
                  d.primitive.line_smooth!=1))return false;
        if(tris&&(!large||d.primitive.line_width!=8||d.primitive.line_stipple!=0||
                  d.primitive.line_smooth!=0||d.primitive.front_polygon_mode||
                  (d.second_original_buffer?d.primitive.back_polygon_mode!=0x1b02u:bool(d.primitive.back_polygon_mode))))return false;
        if(poly&&(!large||d.primitive.line_width!=8||d.primitive.line_stipple!=0||
                   d.primitive.line_smooth!=0||d.primitive.front_polygon_mode||
                   d.primitive.back_polygon_mode!=(poly_line?0x1b01u:poly_points?0x1b00u:0x1b02u)||
                   (poly_smooth_experimental?d.primitive.polygon_smooth!=1:
                    (poly_points||poly_line||poly_stipple)?d.primitive.polygon_smooth!=0:(d.second_original_buffer?d.primitive.polygon_smooth!=0:d.primitive.polygon_smooth.has_value()))||
                   (poly_stipple?d.primitive.polygon_stipple!=1:(d.second_original_buffer?d.primitive.polygon_stipple!=0:d.primitive.polygon_stipple.has_value()))))return false;
        if(poly_stipple){
            if(!d.primitive.polygon_stipple_pattern)return false;
            for(unsigned row=0;row<32;++row)
                if((*d.primitive.polygon_stipple_pattern)[row]!=(std::uint32_t(1)<<row))return false;
        }
        if(!d.count||d.count>(poly?6u:tris?8u:4u)||d.first>0xffffffu||d.count>0x1000000u-d.first||
           !s.complete||!s.width||!s.height||(!large&&(s.width>64||s.height>64))||
           s.target!=1||s.window_offset!=0||
           s.shader_window!=(0x1000u|s.height)||s.clip_h!=(s.width<<16)||s.clip_v!=(s.height<<16)||
           !s.format||(*s.format&0xffffu)!=0x148u||
           ((*s.format>>16)&255u)!=static_cast<unsigned>(std::bit_width(s.width)-1)||
           (*s.format>>24)!=static_cast<unsigned>(std::bit_width(s.height)-1)||
           r.color_mask!=0x01010101u||r.mrt_mask!=0||
           r.viewport_horizontal!=(s.width<<16)||r.viewport_vertical!=(s.height<<16)||
           r.clip_min!=0||r.clip_max!=0x3f800000u||r.depth_test!=1||r.depth_func!=0x201||
           d.clear.depth_mask!=1||!d.primitive.point_size||
           (!loop&&d.primitive.line_smooth.value_or(0))||(!lines&&d.primitive.line_stipple.value_or(0))||
           (!poly_smooth_experimental&&d.primitive.polygon_smooth.value_or(0))||(!poly_stipple&&d.primitive.polygon_stipple.value_or(0)))return false;
        for(unsigned i=0;i<5;++i){
            if(s.dma[i]!=0xfeed0000u||!s.offset[i]||!s.pitch[i]||
               (*s.offset[i]&63u)||(*s.pitch[i]&63u)||*s.pitch[i]>(large?5120u:1024u)||
               *s.offset[i]>=Memory::rsx_local_limit)return false;
            if(i>=1&&i<=3&&(*s.offset[i]||*s.pitch[i]!=64))return false;
        }
        const auto cp=*s.pitch[0],zp=*s.pitch[4],co=*s.offset[0],zo=*s.offset[4];
        const std::uint64_t cn=std::uint64_t(s.height-1)*cp+4*s.width,
                            zn=std::uint64_t(s.height-1)*zp+4*s.width;
        if(cp<4*s.width||zp<4*s.width||cn!=s.color_span||zn!=s.depth_span||
           cn!=color_be.size()||zn!=depth_be.size()||
           cn>Memory::rsx_local_limit-co||zn>Memory::rsx_local_limit-zo||
           overlaps(co,cn,zo,zn))return false;
        // Only independent caller-owned target buffers, and no source
        // alias against staged target ranges (otherwise read-your-writes
        // would require a more general transactional memory overlay).
        const auto actual_overlap=[](auto a,auto b){
            return overlaps(reinterpret_cast<std::uintptr_t>(a.data()),a.size(),
                            reinterpret_cast<std::uintptr_t>(b.data()),b.size());
        };
        if(actual_overlap(color_be,depth_be))return false;
        const auto source_overlap=[&](std::uint64_t off,std::uint64_t n){
            return off+n>Memory::rsx_local_limit||overlaps(off,n,co,cn)||overlaps(off,n,zo,zn);
        };
        const auto& position=d.arrays.attributes[0];const auto color_index=owned_tex?1u:3u;const auto& color=d.arrays.attributes[color_index];
        if(!valid_binding(position,2,3,12,4,d.first,d.count,d.attributes[0])||
           !(owned_tex?valid_binding(color,2,2,8,4,d.first,d.count,d.attributes[color_index]):valid_binding(color,4,4,4,1,d.first,d.count,d.attributes[color_index])))return false;
        for(unsigned i=0;i<16;++i)
            if(i!=0&&i!=color_index&&!d.attributes[i].empty())return false;
        if(source_overlap(std::uint64_t(*position.offset)+std::uint64_t(d.first)*position.stride,d.attributes[0].size())||
           source_overlap(std::uint64_t(*color.offset)+std::uint64_t(d.first)*color.stride,d.attributes[color_index].size())||
           actual_overlap(d.attributes[0],color_be)||actual_overlap(d.attributes[0],depth_be)||
           actual_overlap(d.attributes[color_index],color_be)||actual_overlap(d.attributes[color_index],depth_be))return false;
        constexpr std::array<std::uint8_t,16> texture_fp={
            0x9e,0x01,0x17,0x00,0x88,0x01,0x1c,0x9c,0xc8,0,0,1,0xc8,0,0x3f,0xe1
        };
        const auto& expected_fp=owned_tex?texture_fp:identity_fp;
        if(owned_tex && (d.owned_texture.size()!=20 || actual_overlap(d.owned_texture,color_be) ||
                         actual_overlap(d.owned_texture,depth_be)))return false;
        if(!owned_tex && !d.owned_texture.empty())return false;
        if(!d.fragment.address||!d.fragment.local_offset||(*d.fragment.address&255u)!=1||
           (*d.fragment.address&~255u)!=*d.fragment.local_offset||d.fragment.control!=0x02000440u||
           d.fragment_code.size()!=identity_fp.size()||!std::equal(expected_fp.begin(),expected_fp.end(),d.fragment_code.begin())||
           source_overlap(*d.fragment.local_offset,d.fragment_code.size())||
           actual_overlap(d.fragment_code,color_be)||actual_overlap(d.fragment_code,depth_be))return false;
        if((owned_tex?(p.input_mask!=3||p.output_mask!=0x4001u):(p.input_mask!=9||(p.output_mask!=0x21u&&p.output_mask!=0x25u)))||
           p.requested_timeout!=0x20ffffu||(!owned_tex&&(!p.constant_load||*p.constant_load>464))||d.transform.start!=0||
           !d.transform.load||!*d.transform.load||*d.transform.load>8)return false;
        const auto first_constant=p.constant_load.value_or(0);
        vp_mov::ConstantBank constants{};
        for(unsigned i=0;!owned_tex&&i<4;++i){
            const auto& x=p.constants[first_constant+i];if(!x)return false;
            for(auto lane:*x)if(!std::isfinite(f32(lane)))return false;
            constants[first_constant+i]={*x,15};
        }
        std::vector<std::uint8_t> code;
        for(unsigned i=0;i<*d.transform.load;++i){
            if(!d.transform.program[i])return false;
            for(auto word:*d.transform.program[i])
                for(unsigned j=0;j<4;++j)code.push_back(static_cast<std::uint8_t>(word>>(24-8*j)));
        }
        const auto program=vp_mov::Program::microcode(code,owned_tex?vp_mov::Profile::mov_only:vp_mov::Profile::direct_dp4_constants);
        // Existing profile checker also enforces exact linked input slots,
        // defined POSITION/COL0 and all constants in explicit four rows.
        if(owned_tex)(void)program.fixture_vertex_glsl();
        else (void)program.fixture_matrix_color_glsl(first_constant);
        const auto half_w=float(s.width)*.5f,half_h=float(s.height)*.5f;
        const std::array<std::uint32_t,8> viewport={bits(half_w),bits(half_h),bits(.5f),0,
                                                   bits(half_w),bits(-half_h),bits(.5f),0};
        for(unsigned i=0;i<8;++i)if(r.viewport_transform[i]!=viewport[i])return false;
        const float size=f32(*d.primitive.point_size);
        if(size!=1&&size!=3&&size!=5)return false;
        const int radius=(static_cast<int>(size)-1)/2;
        const std::uint32_t sx=d.clear.scissor_h&0xffffu,sy=d.clear.scissor_v&0xffffu;
        auto sw=d.clear.scissor_h>>16,sh=d.clear.scissor_v>>16;
        // The observed original initial scissor is the existing scoped
        // clear-state reference reset (4096x4096), clipped by the surface.
        if(large&&d.clear.scissor_h==0x10000000u&&d.clear.scissor_v==0x10000000u){sw=s.width;sh=s.height;}
        if(!sw||!sh||sx>=s.width||sy>=s.height||sw>s.width-sx||sh>s.height-sy)return false;
        struct Point{int x,y;std::uint32_t argb;int u=0,v=0;};
        std::array<Point,8> points{};
        for(unsigned i=0;i<d.count;++i){
            vp_mov::Bank input{};
            const auto pa=std::size_t(i)*position.stride,ca=std::size_t(i)*color.stride;
            for(unsigned j=0;j<3;++j) {
                const auto lane=be(d.attributes[0],pa+4*j);if(!std::isfinite(f32(lane)))return false;
                input[0].bits[j]=lane;
            }
            input[0].bits[3]=bits(1);input[0].defined=15;
            if(owned_tex){
                for(unsigned j=0;j<2;++j)input[1].bits[j]=be(d.attributes[color_index],ca+4*j);
                input[1].bits[2]=bits(0);input[1].bits[3]=bits(1);input[1].defined=15;
            }else{
                for(unsigned j=0;j<4;++j)input[3].bits[j]=bits(static_cast<float>(double(d.attributes[color_index][ca+j])/255.0));
                input[3].defined=15;
            }
            const auto out=program.evaluate(input,constants);
            if(out[0].defined!=15||out[owned_tex?7u:1u].defined!=15||out[0].bits[3]!=bits(1)||out[0].bits[2]!=bits(-1))return false;
            const auto x=f32(out[0].bits[0]),y=f32(out[0].bits[1]);
            if(!(x>-1&&x<1&&y>-1&&y<1))return false;
            const double px=double(half_w)*(1+double(x)),py=double(half_h)*(1-double(y));
            int center_x=0,center_y=0;
            if(poly){
                // The original convex hexagon includes fractional x
                // = integer plus .4/.6. Preserve tenth-pixel reference
                // coordinates for interpolation; the measured coverage
                // has no sample ties. Not a general subpixel policy.
                const auto ix=std::round(px*10),iy=std::round(py*10);
                if(std::abs(px-ix/10)>=1.0/65536||std::abs(py-iy/10)>=1.0/65536||
                   !(ix>=30&&ix<=10*(s.width-2)&&iy>=30&&iy<=10*(s.height-2)))return false;
                center_x=static_cast<int>(ix);center_y=static_cast<int>(iy);
            }else if(owned_tri){
                // Exact integer screen vertices, no rounding or edge ties.
                if(px!=std::floor(px)||py!=std::floor(py)||px<1||py<1||
                   px>=s.width||py>=s.height)return false;
                center_x=static_cast<int>(px);center_y=static_cast<int>(py);
            }else if(large){
                // Constrained software reference to the independently
                // measured llvmpipe 8-subpixel-bit point rasterization.
                // Integer-centered square ties choose left/top edges:
                // origin of size5 is rounded center - 3. Do NOT infer
                // this tie policy for other surfaces, sizes or hardware.
                const auto ix=std::round(px),iy=std::round(py);
                if(std::abs(px-ix)>=1.0/512||std::abs(py-iy)>=1.0/512||
                   !(ix>=3&&ix<=s.width-2&&iy>=3&&iy<=s.height-2))return false;
                center_x=static_cast<int>(ix)-(lines||strip||loop||tris?0:1);center_y=static_cast<int>(iy)-(strip||loop||tris?0:1);
            }else{
                // Preserve exact half-integer owned-fixture centers.
                if(px!=std::floor(px)+.5||py!=std::floor(py)+.5)return false;
                center_x=static_cast<int>(px);center_y=static_cast<int>(py);
            }
            if(owned_tex){
                // UV must be exactly Q8 and normalized. Affine interpolation
                // is integer rational because clip W is exactly one.
                const float u=f32(out[7].bits[0]),v=f32(out[7].bits[1]);
                if(!(u>=0&&u<=1&&v>=0&&v<=1)||u*256!=std::floor(u*256)||v*256!=std::floor(v*256))return false;
                points[i]={center_x,center_y,0,static_cast<int>(u*256),static_cast<int>(v*256)};
                continue;
            }
            unsigned rgba[4]{};
            for(unsigned j=0;j<4;++j)if(!byte_lane(f32(out[1].bits[j]),rgba[j]))return false;
            if(loop&&rgba[3]!=0)return false; // no approximation of nonzero AA coverage alpha
            points[i]={center_x,center_y,
                       (rgba[3]<<24)|(rgba[0]<<16)|(rgba[1]<<8)|rgba[2]};
        }
        if(lines){
            // Exact host model for the observed two horizontal segments.
            // No diagonal, reversed direction, other length or width,
            // noninteger center, or generalized stipple behavior admitted.
            for(unsigned i=0;i<4;i+=2){
                if(points[i].y!=points[i+1].y||points[i+1].x-points[i].x!=128)return false;
                for(unsigned j=0;j<128;++j){
                    if(!((0x1234u>>((j/3)%16))&1u))continue;
                    const unsigned wb=2*j+1,wa=256-wb;
                    for(unsigned shift=0;shift<32;shift+=8)
                        if((wa*((points[i].argb>>shift)&255u)+wb*((points[i+1].argb>>shift)&255u))%256==128)
                            return false; // no unvalidated exact rounding tie
                }
            }
        }
        // Validate and generate the observed wide strip's complete sample
        // list before any write. Actual three segments: horizontal east,
        // diagonal northwest, horizontal east. This does not claim other
        // widths, directions, endpoint ties or general line rasterization.
        std::vector<Point> strip_samples;
        if(strip){
            const int dxs[]={128,-128,128},dys[]={0,-108,0};
            strip_samples.reserve(2120);
            for(unsigned i=0;i<3;++i){
                const auto a=points[i],b=points[i+1];
                const int dx=b.x-a.x,dy=b.y-a.y;
                if(dx!=dxs[i]||dy!=dys[i])return false;
                const int L2=dx*dx+dy*dy,D=2*L2;
                for(int y=std::min(a.y,b.y)-3;y<=std::max(a.y,b.y)+3;++y)
                    for(int x=std::min(a.x,b.x)-3;x<=std::max(a.x,b.x)+3;++x){
                        // Doubled pixel-center coordinates; projected t is
                        // dot/D, perpendicular distance uses cross^2.
                        const int X=2*x+1-2*a.x,Y=2*y+1-2*a.y;
                        const int dot=X*dx+Y*dy,cross=X*dy-Y*dx;
                        if(dot<0||dot>=D)continue;
                        // Horizontal edge ties: measured top inclusive,
                        // bottom exclusive. The fixed diagonal has no
                        // exact width-boundary tie (non-square L2).
                        const bool covered=dy?std::int64_t(cross)*cross<25*L2:
                                                 cross<=5*dx&&cross>-5*dx;
                        if(!covered)continue;
                        if(!dot||strip_samples.size()>=2120)return false; // no unvalidated endpoint tie
                        std::uint32_t argb=0;
                        for(unsigned shift=0;shift<32;shift+=8){
                            const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u;
                            const auto numerator=std::uint64_t(D-dot)*av+std::uint64_t(dot)*bv;
                            if(numerator%static_cast<unsigned>(D)==static_cast<unsigned>(L2))return false;
                            argb|=static_cast<std::uint32_t>((numerator+static_cast<unsigned>(L2))/static_cast<unsigned>(D))<<shift;
                        }
                        strip_samples.push_back({x,y,argb});
                    }
            }
            if(strip_samples.size()!=2120)return false;
        }
        // The original smooth loop's four directed segments use exactly
        // the pinned host width-one AA geometry: .5px axial extension
        // and 1px perpendicular half-width. Source alpha is zero, so
        // coverage modulation preserves zero; nonzero alpha is refused.
        // Precompute all samples before touching either private target.
        std::vector<Point> loop_samples;
        if(loop){
            const int dxs[]={128,-128,128,-128},dys[]={0,-108,0,108};
            loop_samples.reserve(1192);
            for(unsigned i=0;i<4;++i){
                const auto a=points[i],b=points[(i+1)%4];
                const int dx=b.x-a.x,dy=b.y-a.y;
                if(dx!=dxs[i]||dy!=dys[i])return false;
                const int L2=dx*dx+dy*dy,D=2*L2;
                const double L=std::sqrt(double(L2));
                for(int y=std::min(a.y,b.y)-2;y<=std::max(a.y,b.y)+2;++y)
                    for(int x=std::min(a.x,b.x)-2;x<=std::max(a.x,b.x)+2;++x){
                        const int X=2*x+1-2*a.x,Y=2*y+1-2*a.y;
                        const int dot=X*dx+Y*dy,cross=X*dy-Y*dx;
                        // Along interval [-.5,L+.5), nearest horizontal
                        // endpoint tie left-inclusive; diagonal has no tie.
                        if(double(dot)<-L||double(dot)>=double(D)+L||
                           std::int64_t(cross)*cross>=4*L2)continue;
                        if(loop_samples.size()>=1192)return false;
                        const double t=(double(dot)/(2*L)+.5)/(L+1);
                        std::uint32_t argb=0;
                        for(unsigned shift=0;shift<32;shift+=8){
                            const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u;
                            const double real=(1-t)*av+t*bv;
                            if(real<0||real>255||std::abs(real-std::floor(real)-.5)<1e-8)return false;
                            argb|=static_cast<std::uint32_t>(std::floor(real+.5))<<shift;
                        }
                        loop_samples.push_back({x,y,argb});
                    }
            }
            if(loop_samples.size()!=1192)return false;
        }
        // Narrow original triangle/quad scopes. Triangle list has two
        // complete triangles and an incomplete two-vertex suffix;
        // the strip/fan/quad strip assemble six ordered triangles
        // (one observed fan triangle is collinear and emits no sample).
        // Independent quad list assembles four triangles, in two pairs.
        // Validate every guest VP output before private-buffer changes.
        // Bounded geometry uses integer-near centers. No edge tie policy
        // inferred: any sample on a covered boundary is rejected.
        std::vector<Point> triangle_samples;
        if(owned_tri){
            const auto a=points[0],b=points[1],c=points[2];
            // Only constant decoded UNORM8 output: no interpolation or
            // hardware rounding approximation.
            if(!owned_tex && (a.argb!=b.argb || a.argb!=c.argb))return false;
            const auto edge=[](Point u,Point v,int x,int y){
                return (2*v.x-2*u.x)*(y-2*u.y)-(2*v.y-2*u.y)*(x-2*u.x);
            };
            const int area=edge(a,b,2*c.x,2*c.y);
            if(!area)return false;
            const int sign=area<0?-1:1;
            for(int y=std::min({a.y,b.y,c.y});y<std::max({a.y,b.y,c.y});++y)
                for(int x=std::min({a.x,b.x,c.x});x<std::max({a.x,b.x,c.x});++x){
                    const int X=2*x+1,Y=2*y+1;
                    const int wa=sign*edge(b,c,X,Y),wb=sign*edge(c,a,X,Y),wc=sign*edge(a,b,X,Y);
                    if(wa<0||wb<0||wc<0)continue;
                    if(!wa||!wb||!wc)return false;
                    if(owned_tex){
                        const auto denominator=std::int64_t(wa+wb+wc)*128;
                        const auto uu=std::int64_t(wa)*a.u+std::int64_t(wb)*b.u+std::int64_t(wc)*c.u;
                        const auto vv=std::int64_t(wa)*a.v+std::int64_t(wb)*b.v+std::int64_t(wc)*c.v;
                        if(uu==denominator || vv==denominator)return false; // no texel tie
                        const auto texel=std::size_t(vv>denominator?12:0)+std::size_t(uu>denominator?4:0);
                        triangle_samples.push_back({x,y,be(d.owned_texture,texel)});
                    }else triangle_samples.push_back({x,y,a.argb});
                }
            if(triangle_samples.empty())return false;
        }
        if(tris){
            const int dxs[]={0,128,0,128,192,320,192,320};
            const int dys[]={0,0,-108,-108,0,0,-108,-108};
            for(unsigned i=0;i<8;++i)
                if(points[i].x-points[0].x!=dxs[i]||points[i].y-points[0].y!=dys[i])return false;
            const unsigned max_samples=quads?27648u:tri_fan?48384u:(tri_strip||quad_strip)?41472u:13824u;
            triangle_samples.reserve(max_samples);
            const auto edge=[](const Point a,const Point b,int X,int Y){
                // Doubled pixel-grid coordinates and exact signed area.
                return (2*b.x-2*a.x)*(Y-2*a.y)-(2*b.y-2*a.y)*(X-2*a.x);
            };
            for(unsigned i=0;i<(quads?4u:6u);i+=(tri_strip||tri_fan||quad_strip||quads)?1u:3u){
                const bool odd=tri_strip&&(i&1u),quad_second=quad_strip&&(i&1u);
                // Quad strip groups i..i+3 (i=0,2,4): the measured
                // shared diagonal is (i+1,i+2), triangles
                // (i,i+1,i+2), (i+1,i+3,i+2). Do not infer the other
                // diagonal or a general quad decomposition policy.
                // Independent QUADS uses another measured diagonal:
                // (i,i+1,i+2), (i,i+2,i+3), i=0,4. Preserve order
                // because these perimeters self-cross at equal depth.
                const unsigned quad_base=(i/2)*4,quad_odd=i&1u;
                const auto a=points[quads?quad_base:tri_fan?0u:i+(odd?1u:0u)],
                           b=points[quads?quad_base+1+quad_odd:i+(quad_second?2u:odd?0u:1u)],
                           c=points[quads?quad_base+2+quad_odd:i+(quad_second?1u:2u)];
                const int signed_area=edge(a,b,2*c.x,2*c.y);
                const int sign=signed_area<0?-1:1,area=sign*signed_area;
                if(tri_fan){
                    const int observed_areas[]={-55296,55296,82944,0,-138240,55296};
                    if(signed_area!=observed_areas[i])return false;
                    if(!area)continue; // only the observed collinear fan triangle
                }else if(area!=55296||(!tri_strip&&!quad_strip&&!quads&&sign!=-1)||
                         (quads&&sign!=(quad_odd?1:-1)))return false;
                for(int y=std::min({a.y,b.y,c.y});y<std::max({a.y,b.y,c.y});++y)
                    for(int x=std::min({a.x,b.x,c.x});x<std::max({a.x,b.x,c.x});++x){
                        const int X=2*x+1,Y=2*y+1;
                        const int wa=sign*edge(b,c,X,Y),wb=sign*edge(c,a,X,Y),wc=sign*edge(a,b,X,Y);
                        if(wa<0||wb<0||wc<0)continue;
                        if(!wa||!wb||!wc||wa+wb+wc!=area||triangle_samples.size()>=max_samples)return false;
                        std::uint32_t argb=0;
                        for(unsigned shift=0;shift<32;shift+=8){
                            const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u,cv=(c.argb>>shift)&255u;
                            const auto numerator=std::uint64_t(wa)*av+std::uint64_t(wb)*bv+std::uint64_t(wc)*cv;
                            if(numerator%static_cast<unsigned>(area)==static_cast<unsigned>(area/2))return false;
                            argb|=static_cast<std::uint32_t>((numerator+static_cast<unsigned>(area/2))/static_cast<unsigned>(area))<<shift;
                        }
                        triangle_samples.push_back({x,y,argb});
                    }
            }
            if(triangle_samples.size()!=max_samples)return false;
        }
        // The observed BACK FILL/POINT/LINE/stipple hexagons are strictly convex,
        // clockwise in guest clip space (positive turns on y-down target).
        // Initial CCW front-face and no culling are reference assumptions.
        // Only this tenth-pixel shape and the named polygon mode qualify.
        std::vector<Point> polygon_samples;
        if(poly){
            const int dxs[]={0,1920,2304,1920,0,-384},dys[]={0,0,540,1080,1080,540};
            const auto edge=[](const Point a,const Point b,int X,int Y){
                return (b.x-a.x)*(Y-a.y)-(b.y-a.y)*(X-a.x);
            };
            for(unsigned i=0;i<6;++i){
                if(points[i].x-points[0].x!=dxs[i]||points[i].y-points[0].y!=dys[i])return false;
                const auto next=points[(i+2)%6];
                if(edge(points[i],points[(i+1)%6],next.x,next.y)<=0)return false;
            }
            if(poly_points){
                // Six width-one point samples, one per original vertex.
                // Measured host integer-center ties select left/top;
                // .4/.6 fractional x select the containing pixel.
                // Coordinates are already positive validated tenths.
                polygon_samples.reserve(6);
                for(unsigned i=0;i<6;++i){
                    const auto q=points[i];
                    polygon_samples.push_back({(q.x-1)/10,(q.y-1)/10,q.argb});
                }
            }else if(poly_line){
                // Six width-one rectangular perimeter edges, including
                // last-to-first. No internal fan diagonals. The observed
                // horizontal edges choose the top row regardless of
                // direction; no perpendicular or endpoint ties occur on
                // the four diagonal edges in this specific geometry.
                polygon_samples.reserve(656);
                for(unsigned i=0;i<6;++i){
                    const auto a=points[i],b=points[(i+1)%6];
                    const int dx=b.x-a.x,dy=b.y-a.y,L2=dx*dx+dy*dy;
                    for(int y=std::min(a.y,b.y)/10-1;y<=(std::max(a.y,b.y)+9)/10;++y)
                        for(int x=std::min(a.x,b.x)/10-1;x<=(std::max(a.x,b.x)+9)/10;++x){
                            const int X=10*x+5-a.x,Y=10*y+5-a.y;
                            const int dot=X*dx+Y*dy,cross=X*dy-Y*dx;
                            if(dot<0||dot>L2)continue;
                            const auto cross2=std::int64_t(cross)*cross;
                            if(dy&&cross2==25LL*L2)return false;
                            if(dy?cross2>=25LL*L2:Y<-5||Y>=5)continue;
                            if(!dot||dot==L2||polygon_samples.size()>=656)return false;
                            std::uint32_t argb=0;
                            for(unsigned shift=0;shift<32;shift+=8){
                                const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u;
                                const auto numerator=std::uint64_t(L2-dot)*av+std::uint64_t(dot)*bv;
                                if(numerator%static_cast<unsigned>(L2)==static_cast<unsigned>(L2/2))return false;
                                argb|=static_cast<std::uint32_t>((numerator+static_cast<unsigned>(L2/2))/static_cast<unsigned>(L2))<<shift;
                            }
                            polygon_samples.push_back({x,y,argb});
                        }
                }
                if(polygon_samples.size()!=656)return false;
            }else if(poly_smooth_experimental){
                // EXPERIMENTAL ideal OpenGL-style polygon AA model.
                // It is explicitly not calibrated to the PS3 reference.
                // Integrate each affine fan triangle over its intersection
                // with a pixel square, then combine all area contributions
                // before creating ONE pixel sample. Internal fan edges are
                // not antialiased independently and cannot create seams.
                // RGB is area-mean; alpha is area-mean times coverage;
                // depth is constant window z=0 with LESS and no blending or
                // alpha test (named experimental reference assumptions).
                struct XY{long double x,y;};
                struct Poly {std::array<XY,8> v{};unsigned n=0;};
                struct Integral {long double area=0;std::array<long double,4> sum{};};
                const auto clip=[](const Poly& in,unsigned axis,long double boundary,int sign){
                    Poly out;
                    if(!in.n)return out;
                    const auto distance=[&](XY v){return sign*((axis?v.y:v.x)-boundary);};
                    const auto push=[&](XY v){if(out.n>=out.v.size())throw std::runtime_error("experimental clip bound");out.v[out.n++]=v;};
                    for(unsigned k=0;k<in.n;++k){
                        const auto a=in.v[k],b=in.v[(k+1)%in.n];
                        const auto da=distance(a),db=distance(b);
                        if(da>=0)push(a);
                        if((da>=0)!=(db>=0)){
                            const auto t=da/(da-db);
                            push({a.x+t*(b.x-a.x),a.y+t*(b.y-a.y)});
                        }
                    }
                    return out;
                };
                int xmin=points[0].x,xmax=xmin,ymin=points[0].y,ymax=ymin;
                for(unsigned i=1;i<6;++i){
                    xmin=std::min(xmin,points[i].x);xmax=std::max(xmax,points[i].x);
                    ymin=std::min(ymin,points[i].y);ymax=std::max(ymax,points[i].y);
                }
                xmin/=10;ymin/=10;xmax=(xmax+9)/10;ymax=(ymax+9)/10;
                if(xmin<0||ymin<0||xmax>static_cast<int>(s.width)||ymax>static_cast<int>(s.height)||
                   xmax-xmin>272||ymax-ymin>108||xmax<=xmin||ymax<=ymin)return false;
                const auto width=static_cast<unsigned>(xmax-xmin),height=static_cast<unsigned>(ymax-ymin);
                std::vector<Integral> totals(std::size_t(width)*height);
                const int observed_areas[]={1036800,1451520,2073600,414720};
                const auto cross=[](XY a,XY b,XY c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);};
                for(unsigned i=1;i<5;++i){
                    const std::array<Point,3> tri={points[0],points[i],points[i+1]};
                    const auto a=tri[0],b=tri[1],c=tri[2];
                    if(edge(a,b,c.x,c.y)!=observed_areas[i-1])return false;
                    for(int y=std::min({a.y,b.y,c.y})/10;y<(std::max({a.y,b.y,c.y})+9)/10;++y)
                        for(int x=std::min({a.x,b.x,c.x})/10;x<(std::max({a.x,b.x,c.x})+9)/10;++x){
                            // Work in local tenth-pixel coordinates to avoid
                            // cancellation when evaluating tiny edge pieces.
                            Poly p;
                            for(auto q:tri)p.v[p.n++]={static_cast<long double>(q.x-10*x),static_cast<long double>(q.y-10*y)};
                            const auto original=p;
                            p=clip(p,0,0,1);p=clip(p,0,10,-1);p=clip(p,1,0,1);p=clip(p,1,10,-1);
                            if(p.n<3)continue;
                            long double area2=0,mx=0,my=0;
                            for(unsigned k=0;k<p.n;++k){
                                const auto a0=p.v[k],b0=p.v[(k+1)%p.n];
                                const auto kross=a0.x*b0.y-b0.x*a0.y;
                                area2+=kross;mx+=(a0.x+b0.x)*kross;my+=(a0.y+b0.y)*kross;
                            }
                            if(std::abs(area2)<1e-12L)continue;
                            if(area2<0)return false;
                            const long double area=area2/2;
                            const XY centroid{mx/(3*area2),my/(3*area2)};
                            const auto denom=cross(original.v[0],original.v[1],original.v[2]);
                            const std::array<long double,3> weights={cross(original.v[1],original.v[2],centroid)/denom,
                                cross(original.v[2],original.v[0],centroid)/denom,cross(original.v[0],original.v[1],centroid)/denom};
                            auto& total=totals[std::size_t(y-ymin)*width+static_cast<unsigned>(x-xmin)];
                            total.area+=area;
                            for(unsigned k=0;k<4;++k){
                                long double mean=0;
                                for(unsigned j=0;j<3;++j)mean+=weights[j]*((tri[j].argb>>(8*k))&255u);
                                total.sum[k]+=mean*area;
                            }
                        }
                }
                polygon_samples.reserve(std::size_t(width)*height);
                for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                    const auto& total=totals[std::size_t(y)*width+x];
                    if(total.area<=1e-12L)continue;
                    if(total.area>100+1e-9L)return false;
                    std::uint32_t argb=0;
                    for(unsigned k=0;k<4;++k){
                        // Coverage applies to alpha only. RGB is the
                        // normalized area-weighted affine mean. Half-up
                        // conversion is the named experimental policy;
                        // tiny numerical error at an exact half is
                        // stabilized for this tightly bounded geometry.
                        const long double value=total.sum[k]/(k==3?100:total.area);
                        if(!std::isfinite(value)||value< -1e-9L||value>255+1e-9L)return false;
                        const auto byte=static_cast<std::uint32_t>(std::floor(std::clamp(value,0.0L,255.0L)+.5L+1e-10L));
                        argb|=byte<<(8*k);
                    }
                    polygon_samples.push_back({xmin+static_cast<int>(x),ymin+static_cast<int>(y),argb});
                }
                if(polygon_samples.size()!=25064)return false;
            }else{
            const unsigned max_samples=poly_stipple?782u:24880u;
            polygon_samples.reserve(max_samples);
            const int observed_areas[]={1036800,1451520,2073600,414720};
            for(unsigned i=1;i<5;++i){
                const auto a=points[0],b=points[i],c=points[i+1];
                const int area=edge(a,b,c.x,c.y);
                if(area!=observed_areas[i-1])return false;
                for(int y=std::min({a.y,b.y,c.y})/10;y<(std::max({a.y,b.y,c.y})+9)/10;++y)
                    for(int x=std::min({a.x,b.x,c.x})/10;x<(std::max({a.x,b.x,c.x})+9)/10;++x){
                        const int X=10*x+5,Y=10*y+5;
                        const int wa=edge(b,c,X,Y),wb=edge(c,a,X,Y),wc=edge(a,b,X,Y);
                        if(wa<0||wb<0||wc<0)continue;
                        if(!wa||!wb||!wc||wa+wb+wc!=area)return false;
                        if(poly_stipple){
                            // Only the captured diagonal table has been
                            // established. This top-origin bit mapping
                            // matches the separate public reference and
                            // freshly pinned GPU raster-mask witness.
                            // Different row/column permutations may agree
                            // on this table; no general mask layout claim.
                            const auto row=(*d.primitive.polygon_stipple_pattern)[static_cast<unsigned>(y)&31u];
                            const auto bit=(static_cast<unsigned>(x)&31u)^24u;
                            if(!((row>>bit)&1u))continue;
                        }
                        if(polygon_samples.size()>=max_samples)return false;
                        std::uint32_t argb=0;
                        for(unsigned shift=0;shift<32;shift+=8){
                            const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u,cv=(c.argb>>shift)&255u;
                            const auto numerator=std::uint64_t(wa)*av+std::uint64_t(wb)*bv+std::uint64_t(wc)*cv;
                            if(numerator%static_cast<unsigned>(area)==static_cast<unsigned>(area/2))return false;
                            argb|=static_cast<std::uint32_t>((numerator+static_cast<unsigned>(area/2))/static_cast<unsigned>(area))<<shift;
                        }
                        polygon_samples.push_back({x,y,argb});
                    }
            }
            if(polygon_samples.size()!=max_samples)return false;
            }
        }
        // Every input/profile check has now passed. No operation below
        // allocates, throws or touches real guest memory; caller still owns
        // private work buffers and decides if the entire FIFO can commit.
        const auto paint=[&](int x,int y,std::uint32_t argb){
            if(x<static_cast<int>(sx)||x>=static_cast<int>(sx+sw)||
               y<static_cast<int>(sy)||y>=static_cast<int>(sy+sh))return;
            const auto zi=std::size_t(y)*zp+std::size_t(x)*4;
            const auto old=be(depth_be,zi);
            if(!(old>>8))return; // exact window z=0, LESS
            put(color_be,std::size_t(y)*cp+std::size_t(x)*4,argb);
            put(depth_be,zi,old&255u); // preserve stencil
        };
        if(lines) {
            // Profile: integer-centered horizontal line, width1; measured
            // llvmpipe top row coverage. Stipple counts one unit per x
            // column, factor 3, least-significant-first, reset each line.
            // Interpolate at x+.5; exact rational denominator 256 for
            // length128, nearest integer (no halfway values for the
            // captured gradient). No floating-point tolerance.
            for(unsigned i=0;i<4;i+=2){
                const auto a=points[i],b=points[i+1];
                for(unsigned j=0;j<128;++j){
                    if(!((0x1234u>>((j/3)%16))&1u))continue;
                    const unsigned wb=2*j+1,wa=256-wb;
                    std::uint32_t packed=0;
                    for(unsigned shift=0;shift<32;shift+=8){
                        const auto av=(a.argb>>shift)&255u,bv=(b.argb>>shift)&255u;
                        packed|=((wa*av+wb*bv+128)/256)<<shift;
                    }
                    paint(a.x+static_cast<int>(j),a.y,packed);
                }
            }
        }else if(strip){
            for(const auto sample:strip_samples)paint(sample.x,sample.y,sample.argb);
        }else if(loop){
            for(const auto sample:loop_samples)paint(sample.x,sample.y,sample.argb);
        }else if(tris||owned_tri){
            for(const auto sample:triangle_samples)paint(sample.x,sample.y,sample.argb);
        }else if(poly){
            for(const auto sample:polygon_samples)paint(sample.x,sample.y,sample.argb);
        }else for(unsigned i=0;i<d.count;++i){
            const auto q=points[i];
            for(int y=std::max(q.y-radius,static_cast<int>(sy));y<=std::min(q.y+radius,static_cast<int>(sy+sh-1));++y)
                for(int x=std::max(q.x-radius,static_cast<int>(sx));x<=std::min(q.x+radius,static_cast<int>(sx+sw-1));++x)
                    paint(x,y,q.argb);
        }
        return true;
    } catch(...) {return false;}
}
}
bool render_rsx_points(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                       std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::points);
}
bool render_rsx_stippled_horizontal_lines(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                         std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::stippled_horizontal_lines);
}
bool render_rsx_wide_line_strip(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::wide_line_strip);
}
bool render_rsx_smooth_line_loop(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::smooth_line_loop);
}
bool render_rsx_triangle_list(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                              std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::triangle_list);
}
bool render_rsx_triangle_strip(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::triangle_strip);
}
bool render_rsx_triangle_fan(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::triangle_fan);
}
bool render_rsx_quad_strip(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                           std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::quad_strip);
}
bool render_rsx_quads(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                      std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::quads);
}
bool render_rsx_polygon_fill(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::polygon_fill);
}
bool render_rsx_polygon_points(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::polygon_points);
}
bool render_rsx_polygon_line(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::polygon_line);
}
bool render_rsx_polygon_stipple(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::polygon_stipple);
}
bool render_rsx_polygon_smooth_experimental(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                           std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::experimental_polygon_smooth);
}
}

namespace cellseed {
bool render_rsx_owned_triangle_list(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                     std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::owned_triangle_list);
}
}

namespace cellseed {
bool render_rsx_owned_texture_list(const RsxPointDraw& d,std::span<std::uint8_t> color_be,
                                     std::span<std::uint8_t> depth_be) noexcept {
    return render_private(d,color_be,depth_be,PrivateTopology::owned_texture_list);
}
}
