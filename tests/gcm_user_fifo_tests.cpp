#include "cellseed/gcm_user_fifo.hpp"
#include <cstdlib>
#include <iostream>
using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T{
    Memory m{64*1024}; UserFifoState s;
    UserFifoWindow w{0x1000,64,0x1100};
    T(){m.set_image_readable({{0x1000,64},{0x1100,12}});m.set_image_writable({{0x1000,64},{0x1100,12}});
        m.write(0x1108,4,UINT32_MAX);}
    FifoPoll go(unsigned put){m.write(0x1100,4,put);return consume_user_fifo(m,w,s);}
};
void commit_batch_and_idle(){
    T t;t.m.write(0x1004,4,0x40050);t.m.write(0x1008,4,0xfedcba98);
    CHECK(t.go(0).status==FifoStatus::ready && !t.s.packets && t.s.ref==UINT32_MAX);
    CHECK(t.go(12).status==FifoStatus::ready && t.s.packets==1 && t.s.nops==1 && t.s.publishes==1);
    CHECK(t.s.get==12 && t.m.read(0x1104,4)==12 && t.m.read(0x1108,4)==0xfedcba98);
    t.m.write(0x1008,4,7);CHECK(t.go(12).status==FifoStatus::ready && t.s.publishes==1 && t.s.ref==0xfedcba98);
    CHECK(t.go(60).status==FifoStatus::ready && t.s.nops==13 && t.s.publishes==2);
}
void reject_entire_bad_batch(){
    for(auto op:{0x40050u,0x41d94u,0x20000000u,0x40040050u,0x42050u}){
        T t;t.m.write(0x1000,4,0x40050);t.m.write(0x1004,4,0xd00d);t.m.write(0x1008,4,op);
        const auto f=t.go(12);CHECK(f.status==(op==0x40050?FifoStatus::partial_packet:FifoStatus::unsupported_packet));
        CHECK(f.offset==8 && f.header==op && !t.s.get && t.s.ref==UINT32_MAX);
        CHECK(!t.s.packets && !t.s.nops && !t.s.publishes && t.m.read(0x1104,4)==0 && t.m.read(0x1108,4)==UINT32_MAX);
    }
}
void boundaries_and_tamper(){
    for(const auto put:{1u,6u,64u,0xfffffffcu}){T t;CHECK(t.go(put).status==FifoStatus::put_range && !t.s.get);}
    T t;CHECK(t.go(8).status==FifoStatus::ready);CHECK(t.go(4).status==FifoStatus::put_range && t.s.get==8);
    for(auto a:{0x1104u,0x1108u}){T z;z.m.write(a,4,7);CHECK(z.go(4).status==FifoStatus::control_write && !z.s.get);}
    T q;q.m.set_image_readable({{0x1000,7},{0x1100,12}});CHECK(q.go(8).status==FifoStatus::invalid_window && !q.s.get);
}
void invalid_windows_and_data_permissions(){
    T t;for(const UserFifoWindow w: {UserFifoWindow{0xfffffffc,16,0x1100},{0x1000,16,0xfffffff8},
        {0x1001,16,0x1100},{0x1000,6,0x1100},{0x1000,16,0x1008},{0x1000,131072,0x1100},{0x1000,8,0x1102},
        {0,16,0x1100},{0x1000,16,0},{0x1000,4,0x1100}}){
        CHECK(consume_user_fifo(t.m,w,t.s).status==FifoStatus::invalid_window && !t.s.get);
    }
    t.m.set_image_writable({{0x1100,8}});CHECK(t.go(8).status==FifoStatus::invalid_window && !t.s.get);
    T z;z.s.get=64;CHECK(z.go(8).status==FifoStatus::invalid_window);
}
void canonical_sync_only(){
    for(const auto w:{0x7c0004acu,0x7c0004adu,0x7c2004acu,0x7c0804acu}){
        Memory m(64);Ppu p;p.gpr[1]=0x1234;p.cr=0x678;p.xer=0xc0000000;
        m.write(0,4,w);auto r=p.step(m);bool supported=w==0x7c0004ac;
        CHECK(r.reason==(supported?Stop::running:Stop::unsupported) && r.retired==unsigned(supported));
        CHECK(p.pc==(supported?4u:0u) && p.gpr[1]==0x1234 && p.cr==0x678 && p.xer==0xc0000000 && m.read(0,4)==w);
    }
}
int main(){commit_batch_and_idle();reject_entire_bad_batch();boundaries_and_tamper();
    invalid_windows_and_data_permissions();canonical_sync_only();std::cout<<"5/5 user FIFO unit cases passed\n";}
