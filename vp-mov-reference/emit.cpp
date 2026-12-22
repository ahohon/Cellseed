#include "io.hpp"
#include <iostream>
#include <string_view>
int main(int argc,char** argv){
    using vp_mov::Profile;
    Profile p=Profile::mov_only;
    if(argc==3){
        const std::string_view flag=argv[1];
        if(flag=="--mov-mul")p=Profile::mov_mul;
        else if(flag=="--mov-mul-add")p=Profile::mov_mul_add;
        else if(flag=="--minmax")p=Profile::finite_minmax;
        else {std::cerr<<"unknown VP profile\n";return 2;}
    }else if(argc!=2){std::cerr<<"usage: vp-emit [--mov-mul|--mov-mul-add|--minmax] upload-prefix.bin\n";return 2;}
    try {const auto s=vp_mov::Program::upload(vp_test_io::read(argv[argc-1]),p).fixture_vertex_glsl();
        std::cout<<s; return std::cout?0:1;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
