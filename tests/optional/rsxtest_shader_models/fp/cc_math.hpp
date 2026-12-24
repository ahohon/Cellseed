#pragma once
#include "transcendental_math.hpp"
namespace fp_prefix {
// NVIDIA NV_fragment_program §§3.11.1.4 and 3.11.4.4.
enum class CC:unsigned {lt=0,eq=1,gt=2,un=3};
CC classify(U bits){
 const U mag=bits&0x7fffffffu;
 if(mag>0x7f800000u)return CC::un;
 if(!mag)return CC::eq;
 return bits>>31?CC::lt:CC::gt;
}
bool cc_le(CC code){return code==CC::lt||code==CC::eq;}
}
