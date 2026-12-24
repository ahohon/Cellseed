#include "rsxtest_diffuse_exact.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <iomanip>
using namespace cellseed::rsxtest_vp_exact;
int main(int argc,char** argv){
 if(argc!=3)return 2;
 const std::string mode=argv[2];if(mode!="strict"&&mode!="separate"&&mode!="fused")return 2;
 std::ifstream f(argv[1],std::ios::binary);
 std::vector<std::uint8_t> code{std::istreambuf_iterator<char>(f),{}};
 try{
  auto p=Program::decode(code);
  for(unsigned n;std::cin>>std::dec>>n;){
   Bank in{},c{};for(unsigned i:{0u,2u,8u}){std::cin>>std::hex>>in[i].defined;for(auto& x:in[i].bits)std::cin>>x;}
   for(unsigned i=0;i<9;++i){std::cin>>std::hex>>c[i].defined;for(auto& x:c[i].bits)std::cin>>x;}
   if(!std::cin)return 3;
   try{const auto model=mode=="separate"?RoundModel::separate_rne:RoundModel::fused_dot_rne;
   Evaluation result;bool taint=false;if(mode=="strict")result=p.evaluate(in,c);else{auto r=p.evaluate_rounded(in,c,model);result=r.result;taint=r.uncalibrated;}const auto& out=result.out;std::cout<<std::dec<<n<<" OK "<<taint;
   std::cout<<" "<<std::hex<<result.temp.defined;for(auto x:result.temp.bits)std::cout<<" "<<x;
   for(unsigned i:{0u,7u,8u,9u}){std::cout<<" "<<std::hex<<out[i].defined;for(auto x:out[i].bits)std::cout<<" "<<x;}std::cout<<"\n";}
   catch(const Error& e){std::cout<<std::dec<<n<<" REFUSE "<<e.slot<<" "<<e.what()<<"\n";}
  }
 }catch(const Error& e){std::cout<<"DECODE REFUSE "<<e.slot<<" "<<e.what()<<"\n";return 1;}
}
