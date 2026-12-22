#include "cellseed/cpu.hpp"
#include <cstdlib>
#include <iostream>
using namespace cellseed;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
int main(){
    Memory mem(32u<<20);
    const std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    CHECK(!mem.map_worker_thread(image,16) && !mem.free_worker_thread());
    CHECK(mem.map_main_stack());
    const auto heap=mem.user_memory_size();
    CHECK(!mem.map_worker_thread(image,0) && !mem.map_worker_thread(image,7) && !mem.map_worker_thread(image,Memory::worker_tls_limit+1));
    CHECK(!mem.covers(Memory::worker_stack_begin,1) && !mem.covers(Memory::worker_tls_base,1));
    mem.write(Memory::initial_sp,8,0xdeadbeef);
    CHECK(mem.map_worker_thread(image,16));
    CHECK(!mem.map_worker_thread(image,16));
    const auto stack=Memory::worker_stack_begin,tls=Memory::worker_tls_base,data=Memory::worker_tls_data;
    CHECK(mem.covers(stack,4096) && !mem.covers(stack,4097) && !mem.covers(stack-1,1) && !mem.covers(stack+4096,1));
    CHECK(mem.data_prefix(stack,8192,true)==4096 && mem.data_prefix(stack+4092,8,true)==4 && !mem.valid_output(stack+4092,8));
    CHECK(mem.covers(tls,0x30+16) && !mem.covers(tls,0x30+17) && !mem.covers(tls-1,1));
    CHECK(mem.data_prefix(tls,8192,true)==0x30+16 && mem.valid_output(data,8));
    std::uint32_t opcode=0;CHECK(!mem.fetch32(stack,opcode)&&!mem.fetch32(tls,opcode));
    for(unsigned i=0;i<0x30;i++)CHECK(mem.read(tls+i,1)==0);
    CHECK(mem.read(data,8)==0x0102030405060708ull && mem.read(data+8,8)==0 && mem.read(stack,8)==0);
    mem.write(data,8,0xabcdef);mem.write(data+8,8,0x9876);mem.write(stack,8,0x42);
    CHECK(!mem.map_worker_thread(image,16) && mem.read(data,8)==0xabcdef && mem.read(data+8,8)==0x9876);
    CHECK(mem.free_worker_thread() && !mem.free_worker_thread() && !mem.covers(stack,1) && !mem.covers(tls,1));
    CHECK(mem.read(Memory::initial_sp,8)==0xdeadbeef);
    CHECK(mem.user_memory_size().total==heap.total && mem.user_memory_size().available==heap.available);
    CHECK(mem.map_worker_thread(image,16) && mem.read(data,8)==0x0102030405060708ull && mem.read(data+8,8)==0 && mem.read(stack,8)==0 && mem.free_worker_thread());
    std::cout<<"worker memory: guarded 4 KiB stack, bounded TLS, NX, rollback and reallocation passed\n";
}
