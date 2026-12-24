#include "divsq_math.hpp"
#include <iostream>
using namespace fp_prefix;
int main(){for(U a,d;std::cin>>std::hex>>a>>d;){try{const U z=divsq(a,d,0);std::cout<<"OK "<<std::hex<<z<<"\n";}catch(const Error& e){std::cout<<"REFUSE "<<e.what()<<"\n";}}}
