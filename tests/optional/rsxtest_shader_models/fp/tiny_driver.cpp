#include "ieee_underflow.hpp"
#include <iostream>
using namespace fp_prefix;
int main(){for(unsigned mode;std::cin>>std::dec>>mode;){U a,b=0;if(!(std::cin>>std::hex>>a))return 2;if(mode&&!(std::cin>>b))return 2;
 try{const U z=mode?multiply_ieee_tiny(a,b,0):ex2_ieee_tiny(a,0);std::cout<<"OK "<<std::hex<<z<<"\n";}catch(const Error& e){std::cout<<"REFUSE "<<e.what()<<"\n";}}}
