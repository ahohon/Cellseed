#include "texture_math.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
using namespace texture_reference;
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::ifstream f(argv[1],std::ios::binary);std::vector<std::uint8_t> t{std::istreambuf_iterator<char>(f),{}};
 for(U a,b;std::cin>>std::hex>>a>>b;){try{auto s=sample(t,a,b);std::cout<<"OK "<<s.uncalibrated;for(auto v:s.rgba)std::cout<<" "<<std::hex<<v;std::cout<<"\n";}catch(const Error& e){std::cout<<"REFUSE "<<e.what()<<"\n";}}
}
