#include <numeric>
#include <functional>
#include "fixture.hpp"
#include <algorithm>
#include <iostream>
using namespace stream_fixture;
namespace {
void require(bool b,const char* s){if(!b)throw std::runtime_error(s);}
void rejected(auto&& op,const char* marker){
    try{(void)op();}catch(const std::invalid_argument& e){
        if(std::string(e.what()).find(marker)==std::string::npos)throw std::runtime_error(std::string("wrong rejection: ")+e.what()+" expected "+marker);
        return;
    }
    throw std::runtime_error(std::string("incorrectly accepted: ")+marker);
}
void set(Bytes& v,std::size_t at,std::uint32_t w){for(unsigned j=0;j<4;j++)v.at(at+j)=static_cast<std::uint8_t>(w>>(24-8*j));}
void check(const Sample& r,const Bytes& a,const Bytes& b,const Bytes& c){
    const auto fifo=ppu_window(commands(r,a,b,c));const auto p=prepare(fifo,r.vertices,r.texture);
    require(p.draws.size()==7 && p.uploads==3,"capture counts");
    const std::array<unsigned,7> starts{0,0,4,0,4,0,0};
    for(unsigned i=0;i<7;i++){
        const auto& d=p.draws[i];require(d.start_slot==starts[i],"batched start id");
        require(d.program->raw==(i<2 || i==3?a:(i==2 || i==4?b:c)),"executable selected from guest state");
    }
    require(p.draws[0].program==p.draws[3].program && p.draws[2].program==p.draws[4].program &&
            p.draws[5].program==p.draws[6].program && p.draws[0].program!=p.draws[5].program,"immutable draw binding and slot replacement");
    auto alt=commands(r,a,b,c,true);require(alt.size()==fifo.size() && std::inner_product(alt.begin(),alt.end(),fifo.begin(),0,std::plus<>(),std::not_equal_to<>())==1,"one mutated FIFO byte");
    auto pb=prepare(alt,r.vertices,r.texture);
    for(unsigned i=0;i<7;i++)require((p.draws[i].software!=pb.draws[i].software)==(i==3),"only affected draw changed");
    const auto baseline=[&]{auto f=r.state;append(f,upload(0,a));append(f,draw());return f;};
    const auto tail=[&](const Bytes& suffix,const char* e){auto f=baseline();append(f,suffix);rejected([&]{return prepare(f,r.vertices,r.texture);},e);};
    auto empty=r.state;append(empty,draw());rejected([&]{return prepare(empty,r.vertices,r.texture);},"installed");
    tail(select(2),"resident");tail(select(1),"resident");tail(upload(15,b),"in-bounds");tail(upload(1,a),"overlap");
    auto pair=upload(4,b);set(pair,8,3);tail(pair,"pair");
    pair=upload(4,b);set(pair,0,0x40081e9c);tail(pair,"pair");
    tail(words({0x81e9c,4,4}),"incomplete");tail(words({0x81e9c,4,4,0x40b80,0}),"complete in-bounds");
    auto long_packet=words({0x81e9c,4,4,0x900b80});long_packet.resize(16+36*4);tail(long_packet,"in-bounds");
    pair=upload(4,b);pair.resize(pair.size()-8);tail(pair,"incomplete");
    pair=upload(4,b);pair[16+b.size()-1]&=0xfe;tail(pair,"LAST"); // valid older draw, invalid tail not published
    pair=upload(4,b);pair[16+15]|=1;tail(pair,"LAST");
    pair=upload(4,b);set(pair,16+b.size()+4,1);tail(pair,"input mask");
    pair=upload(4,b);set(pair,16+b.size()+12,0x4000);tail(pair,"result bit");
    pair=upload(4,b);set(pair,16+b.size()+20,0x30ffff);tail(pair,"timeout");
    pair=upload(4,b);pair[16+16+5]=0x40;pair[16+16+4]=1;tail(pair,"vector"); // known unsupported opcode
    auto half=words({0x41808,5});append(half,select(0));tail(half,"resident");
    half=words({0x41808,5});append(half,upload(5,a));tail(half,"pair");
    tail(words({0x41808,5,0x41808,0}),"complete draw");
    tail(words({0x41808,5,0x41814,0x02000000}),"incomplete");
    tail(words({0x41808,5,0x41814,0x02000000,0x41814,0x02000000,0x41808,0}),"one three-vertex");
    tail(words({0x41808,5,0x41814,0x02000003,0x41808,0}),"outside");
    tail(words({0x20000000}),"contiguous");tail(words({0x4dead,0}),"contiguous");
    tail(words({0x41808,5,0x41814}),"contiguous");
    Bytes bursts;for(unsigned i=0;i<8;i++)append(bursts,upload(0,a));tail(bursts,"upload limit");
    Bytes many;for(unsigned i=0;i<8;i++)append(many,draw());tail(many,"draw count");
    rejected([&]{return prepare(Bytes(fifo_cap+4),r.vertices,r.texture);},"size");
    auto badmem=r.vertices;badmem.resize(4);rejected([&]{return prepare(fifo,badmem,r.texture);},"outside");
    // Selecting a nonzero program whose last instruction lands at logical slot 15 is valid.
    auto edge=r.state;append(edge,upload(slots-b.size()/16,b));append(edge,draw());
    require(prepare(edge,r.vertices,r.texture).draws.size()==1,"last valid slot");
}
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    try{
        const auto a=stream_file::read(argv[1],128),b=stream_file::read(argv[2],128),c=stream_file::read(argv[3],128);
        const auto r=resources();check(r,a,b,c);
        const std::filesystem::path dir=argv[4];std::filesystem::create_directories(dir);
        stream_file::write(dir/"fifo.bin",ppu_window(commands(r,a,b,c)));
        stream_file::write(dir/"different-start.bin",ppu_window(commands(r,a,b,c,true)));
        stream_file::write(dir/"reuploads.bin",ppu_window(reuploads(r,a,c)));
        stream_file::write(dir/"vertices.bin",r.vertices);stream_file::write(dir/"texture.bin",r.texture);
        std::cout<<"single guest FIFO: 7 draw scopes, slot persistence/standalone rebind/overwrite; malformed, bounds, stale selection and work limit cases passed\n";
    }catch(const std::exception& e){std::cerr<<"stream tests: "<<e.what()<<'\n';return 1;}
}
