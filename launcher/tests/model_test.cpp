#include "../src/model.hpp"
#include <cassert>
#include <cwchar>
#include <iostream>
int main(){
 assert(!valid_id(-1)&&!valid_id(5)&&valid_id(0)&&valid_id(4));
 assert(fixed_command(L"C:\\Папка с пробелами\\cellseed.exe",0)==L"\"C:\\Папка с пробелами\\cellseed.exe\" --demo-ppu");
 assert(fixed_command(L"C:\\x\\cellseed.exe",3)==L"\"C:\\x\\cellseed.exe\" --demo-sched 3");
 assert(fixed_command(L"C:\\x\\rsx-draw.exe",4)==L"\"C:\\x\\rsx-draw.exe\" synthetic-fifo.bin synthetic-positions.bin");
 assert(fixed_command(L"\"bad",0).empty()&&fixed_command(L"",0).empty()&&fixed_command(L"a",9).empty());
 for(auto& d:demos){assert(!std::wcspbrk(d.exe,L"/\\:&|<>"));assert(!std::wcspbrk(d.args,L"&|<>%\""));assert(d.title[0]&&d.desc1[0]&&d.desc2[0]);}
 std::cout<<"5 named demo routes, path quoting and invalid IDs: OK\n";
}
