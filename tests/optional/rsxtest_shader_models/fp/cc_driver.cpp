#include "cc_math.hpp"
#include <iostream>
using namespace fp_prefix;
int main(){for(U x;std::cin>>std::hex>>x;){auto v=classify(x);std::cout<<unsigned(v)<<" "<<cc_le(v)<<"\n";}}
