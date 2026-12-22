#include "bridge.hpp"
#include <bit>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
namespace matrix_draw_ref {
namespace {
constexpr std::size_t fifo_cap=65536,vertex_cap=8192,draw_cap=128,deferred_cap=4096;
std::uint32_t be(std::span<const Byte> data,std::size_t i){
    if(i>data.size()||data.size()-i<4)throw std::invalid_argument("short BE word");
    return (std::uint32_t(data[i])<<24)|(std::uint32_t(data[i+1])<<16)|(std::uint32_t(data[i+2])<<8)|data[i+3];
}
[[noreturn]] void stop(std::size_t pc,std::uint32_t method,const std::string& why){
    char hex[9];constexpr char digits[]="0123456789abcdef";
    for(int i=0;i<8;++i)hex[i]=digits[(method>>(4*(7-i)))&15];
    hex[8]=0;
    throw std::invalid_argument("shader/draw inspection stopped at FIFO byte "+std::to_string(pc)+" method 0x"+hex+": "+why);
}
std::span<const Byte> local(std::span<const Window> ws,std::uint64_t offset,std::size_t size){
    if(offset+size>(std::uint64_t(1)<<28))throw std::invalid_argument("local address exceeds bounded 28-bit capture");
    for(const auto& w:ws)if(offset>=w.local_offset && offset-w.local_offset<=w.bytes.size() && size<=w.bytes.size()-(offset-w.local_offset))
        return w.bytes.subspan(static_cast<std::size_t>(offset-w.local_offset),size);
    throw std::invalid_argument("guest local read outside provided windows");
}
// Explicitly recognized state vocabulary, not no-op implementations. This
// observer preserves every raw value and stamps it onto each future draw.
// A rendering consumer MUST handle these states before publishing pixels.
bool deferred(std::uint32_t m){
    switch(m){
    case 0x0324:case 0x0370: // color masks
    case 0x0a00:case 0x0a04:case 0x0394:case 0x0398: // viewport / depth range
    case 0x1d90:case 0x0a74:case 0x0a6c: // clear color / depth enable/function
    case 0x0194:case 0x018c:case 0x01b4:case 0x01b8:case 0x0198: // surface DMA
    case 0x0208:case 0x020c:case 0x0210:case 0x0214:case 0x0218:case 0x021c: // format/pitch/offset
    case 0x022c:case 0x0280:case 0x0284:case 0x0288:case 0x028c: // zeta/MRT pitch/offset
    case 0x0220:case 0x02b8:case 0x0200:case 0x0204:case 0x1d88:case 0x1d94: // RT enable/extent/clear
    case 0x1ee0:case 0x1db4:case 0x1db8:case 0x03b8:case 0x03bc: // point/line state
    case 0x182c:case 0x1838:case 0x147c: // polygon mode/smooth/stipple
    case 0x08c0:case 0x08c4: // scissor
        return true;
    default:break;
    }
    return (m>=0x0a20&&m<=0x0a3c&&(m&3)==0) || (m>=0x1480&&m<=0x14fc&&(m&3)==0);
}
vp_mov::Register pos(std::span<const Byte> data){
    vp_mov::Register r{{be(data,0),be(data,4),be(data,8),0x3f800000},15};
    for(auto x:r.bits)if(!std::isfinite(std::bit_cast<float>(x)))throw std::invalid_argument("nonfinite F32 position");
    return r;
}
vp_mov::Register col(std::span<const Byte> data){
    vp_mov::Register r{};r.defined=15;
    // UB is four separate normalized bytes in increasing address order,
    // not a BE packed u32. This is the reference CPU conversion to f32.
    for(unsigned i=0;i<4;++i)r.bits[i]=std::bit_cast<std::uint32_t>(float(double(data[i])/255.0));
    return r;
}
void fp_profile(std::span<const Byte> b){
    // Exact previously validated full-float identity MOV COL0 -> R0, LAST.
    // Check fields through original stored word order (per-word half swapped).
    if(b.size()!=16||be(b,0)!=0x3e010100||be(b,4)!=0xc8011c9d||be(b,8)!=0xc8000001||be(b,12)!=0xc8003fe1)
        throw std::invalid_argument("FP outside identity COL0 MOV profile");
}
struct ShaderState {
    Bytes vp_raw;
    std::optional<vp_mov::Program> vp;
    std::optional<vp_mov::MatrixConstants> matrix;
    std::optional<std::uint32_t> fp_address;
    std::optional<std::uint32_t> fp_control,attr_mask,result_mask,timeout;
    bool upload_pending=false;
    std::array<Attribute,2> arrays{};
    std::array<bool,2> format{},address{};
};
}
Inspection inspect(std::span<const Byte> fifo,std::span<const Window> memory){
    if(fifo.empty()||fifo.size()>fifo_cap||fifo.size()%4||memory.empty()||memory.size()>16)
        throw std::invalid_argument("bounded capture size");
    std::uint64_t capture_bytes=0;
    for(std::size_t i=0;i<memory.size();++i){
        const auto& w=memory[i];capture_bytes+=w.bytes.size();
        if(w.bytes.empty()||std::uint64_t(w.local_offset)+w.bytes.size()>(1ull<<28)||capture_bytes>(16ull<<20))throw std::invalid_argument("invalid local window");
        for(std::size_t j=0;j<i;++j){const auto& a=memory[j];
            if(w.local_offset<std::uint64_t(a.local_offset)+a.bytes.size()&&a.local_offset<std::uint64_t(w.local_offset)+w.bytes.size())throw std::invalid_argument("overlapping local windows");
        }
    }
    Inspection out;ShaderState state;std::optional<Draw> draw;
    Bytes constant_packets;unsigned constant_rows=0;
    std::size_t total_vertices=0;
    for(std::size_t at=0;at<fifo.size();){
        const auto pc=at;const auto header=be(fifo,at);at+=4;
        if(!header){++out.packets;continue;}
        // Explicit CELL GCM software flip token observed in the published
        // 0.32 trace; it is not an ordinary subchannel-zero register write.
        // Retain only the final token, never complete a flip or advance GET.
        if(header==0x0004feacu){
            if(draw||state.upload_pending||constant_rows||out.draws.empty()||fifo.size()-at!=4||out.pending_flip)
                stop(pc,0xfeac,"flip token must follow fully inspected draw scopes and terminate capture");
            const auto buffer=be(fifo,at);if(buffer>7)stop(pc,0xfeac,"display buffer index outside bounded token profile");
            out.pending_flip=buffer;at+=4;++out.packets;continue;
        }
        const auto mode=header&0xe0030003u,count=(header>>18)&2047u,method=header&0x1ffcu;
        const bool fixed=mode==0x40000000u;
        if((mode!=0&&!fixed)||(header&0xe000u)||!count||count>(fifo.size()-at)/4||(!fixed&&method+4*(count-1)>0x1ffcu))
            stop(pc,method,"unsupported or incomplete contiguous packet");
        const auto payload=at;at+=count*4;++out.packets;
        auto value=[&](unsigned i){return be(fifo,payload+4*i);};
        auto exactly=[&](std::uint32_t m,unsigned n){return !fixed&&method==m&&count==n;};
        try{
            if(state.upload_pending){
                if(fixed||method!=0xb80||count%4||count>32)stop(pc,method,"expected complete VP upload payload");
                state.vp_raw.assign(fifo.begin()+payload,fifo.begin()+at);
                auto vp=vp_mov::Program::microcode(state.vp_raw,vp_mov::Profile::direct_dp4_constants);
                unsigned used=0;
                for(const auto& m:vp.moves()){
                    if(!m.src_constant)used|=1u<<m.src;
                    if(m.binary()&&!m.rhs.constant)used|=1u<<m.rhs.reg;
                }
                if(used!=9)stop(pc,method,"VP must use input ATTR0 and ATTR3 only");
                state.vp=std::move(vp);state.upload_pending=false;continue;
            }
            if(constant_rows&&method!=0x1efc)stop(pc,method,"incomplete matrix row upload");
            if(method==0x1e9c){
                if(draw||!exactly(0x1e9c,2)||value(0)!=0||value(1)!=0)stop(pc,method,"only slot-zero upload/start pair");
                state.upload_pending=true;state.vp.reset();state.attr_mask.reset();state.result_mask.reset();state.timeout.reset();continue;
            }
            if(method==0x1efc){
                if(draw||fixed||(count!=5&&count!=17))stop(pc,method,"only four direct constant rows");
                if(count==17&&constant_rows)stop(pc,method,"interleaved constant packets");
                constant_packets.insert(constant_packets.end(),fifo.begin()+pc,fifo.begin()+at);
                constant_rows+=(count-1)/4;
                if(constant_rows==4){state.matrix=vp_mov::MatrixConstants::decode(constant_packets);constant_rows=0;constant_packets.clear();}
                continue;
            }
            if(method==0x1ff0||method==0x1ff4||method==0x1ef8){
                if(draw||!exactly(method,1)||!state.vp)stop(pc,method,"shader state outside installed program");
                if(method==0x1ff0){if(value(0)!=9)stop(pc,method,"expected ATTR0/3 mask");state.attr_mask=value(0);}
                if(method==0x1ff4){if(value(0)!=0x21&&value(0)!=0x25)stop(pc,method,"only reported diffuse/point-size result masks");state.result_mask=value(0);}
                if(method==0x1ef8){if(value(0)!=0x20ffff)stop(pc,method,"expected bounded transform timeout mask");state.timeout=value(0);}
                continue;
            }
            if(method==0x08e4||method==0x1d60){
                if(draw||!exactly(method,1))stop(pc,method,"unsupported FP binding");
                if(method==0x08e4){if((value(0)&0xf00000ffu)!=1)stop(pc,method,"local aligned FP address required");state.fp_address=value(0)&~255u;state.fp_control.reset();}
                else {if(!state.fp_address||value(0)!=0x02000440)stop(pc,method,"expected defined local full-float FP control");state.fp_control=value(0);}
                continue;
            }
            if(method==0x1740||method==0x174c||method==0x1680||method==0x168c){
                if(draw||!exactly(method,1))stop(pc,method,"attribute binding outside scope");
                const unsigned slot=(method==0x174c||method==0x168c)?1:0;
                auto& a=state.arrays[slot];const auto v=value(0);
                if(method==0x1740||method==0x174c){
                    const unsigned stride=(v>>8)&255u;
                    if((v&0xffff00ffu)!=(slot?0x44u:0x32u)||stride<(slot?4u:12u)||(!slot&&stride%4))stop(pc,method,"expected frequency=0, F32x3 or normalized UBx4 and valid stride");
                    a.stride=stride;a.components=slot?4:3;a.type=slot?4:2;state.format[slot]=true;
                }else{if(v&0xf0000000u||(!slot&&(v&3)))stop(pc,method,"expected bounded local attribute offset");a.offset=v;state.address[slot]=true;}
                continue;
            }
            if(method==0x1714||method==0x0100){
                if(draw||(!fixed&&count!=1))stop(pc,method,"unsupported cache invalidate/NOP packet");
                for(unsigned j=0;j<count;++j)if(value(j)!=0)stop(pc,method,"nonzero cache invalidate/NOP parameter");
                continue;
            }
            if(method==0x1808){
                if(!exactly(method,1))stop(pc,method,"invalid BEGIN/END packet");
                const auto type=value(0);
                if(type){
                    if(draw||type>10||out.draws.size()>=draw_cap)stop(pc,method,"unsupported topology or draw scope limit");
                    if(!state.vp||!state.matrix||!state.fp_address||!state.fp_control||!state.attr_mask||!state.result_mask||!state.timeout||!state.format[0]||!state.format[1]||!state.address[0]||!state.address[1])stop(pc,method,"incomplete vertex/fragment/constant state");
                    // Validate exact linkage: constants in bound rows, ATTR0/3,
                    // POSITION+COL0 defined. This does not execute GL/Vulkan.
                    (void)state.vp->fixture_matrix_color_glsl(state.matrix->first);
                    const auto fp=local(memory,*state.fp_address,16);fp_profile(fp);
                    draw=Draw{};draw->begin_byte=static_cast<std::uint32_t>(pc);draw->primitive=type;
                    draw->position=state.arrays[0];draw->color=state.arrays[1];draw->matrix=*state.matrix;
                    draw->input_mask=*state.attr_mask;draw->result_mask=*state.result_mask;draw->transform_timeout=*state.timeout;
                    draw->fp_address=*state.fp_address;draw->fp_control=*state.fp_control;
                    draw->vp_code=state.vp_raw;draw->fp_code.assign(fp.begin(),fp.end());
                    // Preserve the actual chronological writes up to this draw.
                    // Clears are events, not state; the list is explicitly deferred.
                    draw->deferred_state=out.deferred_writes;
                }else{
                    if(!draw||draw->vertices.empty())stop(pc,method,"END without nonempty draw");
                    draw->end_byte=static_cast<std::uint32_t>(pc);
                    out.draws.push_back(std::move(*draw));draw.reset();
                }
                continue;
            }
            if(method==0x1814){
                if(!draw||(!fixed&&count!=1))stop(pc,method,"vertex batch outside active draw or unsupported packet");
                // The raw draw range preserves even surplus vertices (e.g.
                // TRIANGLES 8 in primitives): assembly is not a shader task.
                const auto constants=draw->matrix.bank();
                for(unsigned j=0;j<count;++j){
                    const auto start=value(j)&0x00ffffffu,n=(value(j)>>24)+1;
                    if(n>0x1000000u-start||n>vertex_cap-total_vertices)stop(pc,method,"vertex range/budget");
                    draw->batches.push_back({start,n});
                    for(unsigned i=0;i<n;++i){
                        const auto index=start+i;
                        const auto pa=std::uint64_t(draw->position.offset)+std::uint64_t(draw->position.stride)*index;
                        const auto ca=std::uint64_t(draw->color.offset)+std::uint64_t(draw->color.stride)*index;
                        Vertex v{};v.index=index;v.position_input=pos(local(memory,pa,12));v.color_input=col(local(memory,ca,4));
                        vp_mov::Bank input{};input[0]=v.position_input;input[3]=v.color_input;
                        const auto output=state.vp->evaluate(input,constants);
                        if(output[0].defined!=15||output[1].defined!=15)stop(pc,method,"VP did not define POSITION/COL0");
                        v.clip_position=output[0];v.color_output=output[1]; // served by exact identity FP
                        draw->vertices.push_back(v);++total_vertices;
                    }
                }
                continue;
            }
            // Every method in a packet must be a named render-state method.
            // We expressly defer all of these effects and never return pixels.
            if(draw||fixed)stop(pc,method,"unsupported method inside draw/fixed render-state packet");
            for(unsigned j=0;j<count;++j){
                const auto m=method+j*4;
                if(!deferred(m))stop(pc,m,"unrecognized method; inspection stops before rendering");
                if(out.deferred_writes.size()>=deferred_cap)stop(pc,m,"deferred state budget");
                out.deferred_writes.push_back({static_cast<std::uint32_t>(pc),m,value(j)});
            }
        }catch(const std::invalid_argument&e){
            // Add FIFO address context for decoder or bounds faults, while
            // preserving an already precise packet diagnostic.
            const std::string msg=e.what();if(msg.starts_with("shader/draw inspection stopped"))throw;
            stop(pc,method,msg);
        }
    }
    if(draw||state.upload_pending||constant_rows||out.draws.empty())stop(fifo.size(),0,"incomplete or empty draw capture");
    return out;
}
}
