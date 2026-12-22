#include "texture.hpp"
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
namespace {
texture_ref::Bytes read(const char* path,std::size_t limit) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);const auto n=in.tellg();
    if(!in || n<0 || static_cast<std::uint64_t>(n)>limit)throw std::invalid_argument("missing or oversized input");
    texture_ref::Bytes b(static_cast<std::size_t>(n));in.seekg(0);
    if(!b.empty()&&!in.read(reinterpret_cast<char*>(b.data()),n))throw std::invalid_argument("short input");
    if(in.peek()!=std::char_traits<char>::eof() || in.bad())throw std::invalid_argument("input changed while reading");
    return b;
}
std::int32_t q(std::string_view s) {
    std::int32_t value{};const auto [end,e]=std::from_chars(s.data(),s.data()+s.size(),value);
    if(e!=std::errc{} || end!=s.data()+s.size())throw std::invalid_argument("need a signed Q16 integer");
    return value;
}
}
int main(int argc,char** argv){
    if(argc!=5){std::cerr<<"usage: texture-probe STATE-BE.bin GUEST-TEXELS.bin U-Q16 V-Q16\n";return 2;}
    try {
        const auto tex=texture_ref::Texture::decode(read(argv[1],4096),read(argv[2],16u<<20));
        const auto p=tex.nearest(q(argv[3]),q(argv[4]));
        std::cout<<"reference size="<<tex.width()<<'x'<<tex.height()<<" rgba8="<<std::hex<<std::setfill('0');
        for(const auto b:{p.r,p.g,p.b,p.a})std::cout<<std::setw(2)<<unsigned(b);
        std::cout<<'\n';
    } catch (const std::exception& e){std::cerr<<"texture-probe: "<<e.what()<<'\n';return 2;}
}
