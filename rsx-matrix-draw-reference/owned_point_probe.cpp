// Optional owned fixture entry; deliberately reuse the validated standalone
// Vulkan pipeline with a 16x16 render viewport. It has no live guest memory.
#define main published_point_probe_unused_main
#include "point_probe.cpp"
#undef main
int main(int argc,char** argv) {
    try {
        const std::string_view mode=argc>1?argv[1]:"";
        if((mode=="vertex"&&argc!=5)||(mode=="render"&&argc!=8)||(mode!="vertex"&&mode!="render"))
            throw std::invalid_argument("owned POINTS vertex/render");
        const auto fifo=read(argv[2],65536),fp=read(argv[3],4096),v=read(argv[4],1<<20);
        const std::array<matrix_draw_ref::Window,2> windows={{{0x6000,fp},{0x4000,v}}};
        const auto capture=matrix_draw_ref::inspect(fifo,windows);
        if(capture.pending_flip||capture.draws.size()!=1)throw std::runtime_error("only one authored nonpublished POINTS scope");
        const auto& d=capture.draws[0];
        if(d.primitive!=1||d.vertices.size()!=4||d.batches.size()!=1||d.batches[0].start!=1)
            throw std::runtime_error("owned fixture draw shape");
        if(mode=="vertex"){std::cout<<shader(d);return 0;}
        Context ctx;ctx.init(0);ctx.setup(argv[5],argv[6],d,0,false,false,16,16);
        const auto pixels=ctx.draw(d,0,3.f);
        std::ofstream out(argv[7],std::ios::binary);
        if(!out.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size())))
            throw std::runtime_error("owned point readback");
        std::cerr<<"Vulkan "<<ctx.props.deviceName<<" owned 16x16 POINTS viewport, no guest writeback\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
