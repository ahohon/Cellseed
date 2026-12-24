#include "transcendental_math.hpp"
#include <iostream>
using namespace fp_prefix;
int main(){for(unsigned mode;std::cin>>std::dec>>mode;){U x;if(!(std::cin>>std::hex>>x))return 2;
 try{const U z=mode==0?lg2_math(x,0):ex2_math(x,0);std::cout<<"OK "<<std::hex<<z<<"\n";}catch(const Error& e){std::cout<<"REFUSE "<<e.what()<<"\n";}}}
