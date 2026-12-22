#include "cellseed/ram_output.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>
using namespace cellseed;using U=std::uint64_t;
static_assert(sizeof(RamOutput)<1024, "RAMFS quota must not reside on the stack");
static_assert(RamOutput::capacity==1024*1024);
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T{
    static constexpr unsigned path=0x1000,fd=0x1104,count=0x1110,data=0x1128;
    static constexpr U fault=0xffffffff8001000dull,bad=0xffffffff8001002aull;
    Memory m{0x3000};Ppu p;RamOutput f;
    T(){m.set_image_readable({{0x1000,0x200}});m.set_image_writable({{0x1100,0x100}});
        constexpr char name[]="/app_home/output.txt";for(unsigned i=0;i<sizeof name;++i)m.write(path+i,1,name[i]);
        m.write(fd,4,0xbadf00d);m.write(count,8,UINT64_MAX);m.write(data,8,0x41ff001b420a0d43ull);}
    Stop call(unsigned n,U a=0,U b=0,U c=0,U d=0,U e=0,U g=0){p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;p.gpr[7]=e;p.gpr[8]=g;return f.syscall(n,p,m);}
    Stop open(){return call(801,path,0x241,fd,0666);}
    Stop wr(U a,U b,U n,U o=count){return call(803,a,b,n,o);}
    void opened(){CHECK(open()==Stop::running && !p.gpr[3] && m.read(fd,4)==3 && f.live() && f.exists() && f.opens()==1);}
};
void genuine_bytes_and_reopen(){
    T t;t.opened();CHECK(t.wr(3,T::data,8)==Stop::running && !t.p.gpr[3]);
    CHECK(t.f.bytes().size()==8 && t.f.bytes()[1]==255 && t.m.read(T::count,8)==8);
    CHECK(t.wr(3,T::data+3,2)==Stop::running && t.f.bytes().size()==10 && t.f.bytes()[9]==0x42);
    std::ostringstream full,summary;
    t.f.print_capture(full);
    t.f.print_capture(summary,false);
    CHECK(summary.str()=="lv2.ramfs.path=/app_home/output.txt exists=1 open=1 bytes=10 opens=1 writes=2 closes=0\n");
    CHECK(full.str()==summary.str()+"lv2.ramfs.data_hex=41ff001b420a0d431b42\n");
    CHECK(t.call(804,3)==Stop::running && t.f.closes()==1 && !t.f.live());
    CHECK(t.open()==Stop::running && t.f.opens()==2 && t.f.bytes().empty() && t.f.live());
    CHECK(t.wr(3,T::data,1)==Stop::running && t.f.bytes().size()==1 && t.f.bytes()[0]==0x41);
    t.f.process_terminated();CHECK(!t.f.live() && t.f.closes()==1 && t.f.bytes()[0]==0x41);
}
void no_destructive_open_before_validation(){
    for(unsigned i=0;i<12;++i){
        T t;t.opened();CHECK(t.wr(3,T::data,5)==Stop::running);if(i!=10)CHECK(t.call(804,3)==Stop::running);
        t.m.write(T::fd,4,0x12345678);
        U ptr=T::path,flags=0x241,out=T::fd,mode=0666,arg=0,size=0;Stop want=Stop::model_limit;
        switch(i){case 0:ptr=0;want=Stop::running;break;case 1:ptr=0x11ff;t.m.write(ptr,1,'X');want=Stop::running;break;
        case 2:ptr+=U{1}<<32;want=Stop::running;break;case 3:flags=0x401;break;case 4:out=0x11fe;want=Stop::running;break;
        case 5:out=0x1000;want=Stop::running;break;case 6:mode=0600;break;case 7:arg=1;break;case 8:size=8;break;
        case 9:t.m.write(ptr+1,1,'z');break;case 10:break;case 11:for(unsigned j=0;j<256;++j)t.m.write(ptr+j,1,'z');break;}
        CHECK(t.call(801,ptr,flags,out,mode,arg,size)==want);
        CHECK(t.f.opens()==1 && t.f.bytes().size()==5 && t.f.bytes()[0]==0x41);
        CHECK(t.f.live()==(i==10) && t.m.read(T::fd,4)==0x12345678);
        if(want==Stop::running)CHECK(t.p.gpr[3]==T::fault);
    }
}
void count_overlap_and_zero_length(){
    T t;t.opened();auto heap=t.m.allocate_pages(65536,65536);CHECK(heap);
    t.m.write(heap+65528,8,0x0123456789abcdefull);
    CHECK(t.wr(3,heap+65528,8,heap+65528)==Stop::running && !t.p.gpr[3]);
    CHECK(t.f.bytes()[0]==1 && t.f.bytes()[7]==0xef && t.m.read(heap+65528,8)==8);
    CHECK(t.wr(3,U{1}<<32,0)==Stop::running && t.p.gpr[3]==T::fault && t.f.writes()==1);
    CHECK(t.wr(3,0xdeadbeef,0)==Stop::running && !t.p.gpr[3] && !t.m.read(T::count,8) && t.f.bytes().size()==8);
}
void faults_and_cap_transactionality(){
    for(unsigned i=0;i<10;++i){
        T t;t.opened();CHECK(t.wr(3,T::data,3)==Stop::running);t.m.write(T::count,8,UINT64_MAX);
        U fd=3,src=T::data,n=5,dst=T::count;auto want=Stop::running;U code=T::fault;
        switch(i){case 0:fd=4;code=T::bad;break;case 1:src=0;break;case 2:src=0x11fd;break;
        case 3:dst=0x1104;break;case 4:dst=0x1000;break;case 5:n=UINT64_MAX;want=Stop::model_limit;break;
        case 6:n=RamOutput::capacity-2;want=Stop::model_limit;break;case 7:src+=U{1}<<32;break;
        case 8:dst=U{1}<<32;break;case 9:CHECK(t.call(804,3)==Stop::running);code=T::bad;break;}
        CHECK(t.wr(fd,src,n,dst)==want);if(want==Stop::running)CHECK(t.p.gpr[3]==code);
        CHECK(t.m.read(T::count,8)==((i==0 || i==1 || i==9)?0:UINT64_MAX));
        CHECK(t.f.bytes().size()==3 && t.f.writes()==1 && t.f.bytes()[1]==255);
    }
    T t;CHECK(t.call(804,3)==Stop::running && t.p.gpr[3]==T::bad && !t.f.exists());
    CHECK(t.call(802,3)==Stop::unhandled_syscall && !t.f.exists());
}
void exact_capacity_and_over_limit(){
    T t;t.opened();constexpr auto cap=RamOutput::capacity;
    auto heap=t.m.allocate_pages(cap,65536);CHECK(heap);
    t.m.write(heap,1,0x27);t.m.write(heap+cap-4,1,0x93);
    CHECK(t.wr(3,T::data,3)==Stop::running && !t.p.gpr[3]);
    CHECK(t.wr(3,heap,cap-3)==Stop::running && !t.p.gpr[3]);
    CHECK(t.m.read(T::count,8)==cap-3 && t.f.bytes().size()==cap && t.f.writes()==2);
    auto correct=[&]{const auto bytes=t.f.bytes();return bytes.size()==cap &&
        bytes[0]==0x41 && bytes[1]==0xff && bytes[2]==0 && bytes[3]==0x27 &&
        bytes.back()==0x93 && std::all_of(bytes.begin()+4,bytes.end()-1,[](auto x){return x==0;});};
    CHECK(correct());t.m.write(T::count,8,UINT64_MAX);
    // A readable byte, not an invalid source, must hit the quota. Remain open,
    // preserve the complete file/count and do not fabricate guest success.
    CHECK(t.wr(3,T::data,1)==Stop::model_limit && t.p.gpr[3]==3);
    CHECK(t.m.read(T::count,8)==UINT64_MAX && t.f.writes()==2 && t.f.live() && correct());
    CHECK(t.wr(3,T::data,0)==Stop::running && !t.p.gpr[3]);
    CHECK(t.m.read(T::count,8)==0 && t.f.bytes().size()==cap && t.f.writes()==3 && correct());
    CHECK(t.call(804,3)==Stop::running && t.open()==Stop::running && t.f.bytes().empty());
    CHECK(t.wr(3,T::data,1)==Stop::running && t.f.bytes().size()==1 && t.f.bytes()[0]==0x41);
}
void process_and_address_space_isolation(){
    Lv2Process proc;CHECK(proc.enable_ram_output() && !proc.enable_ram_output());
    Memory m(0x2000);m.set_image_readable({{0x1000,64}});m.set_image_writable({{0x1100,8}});
    constexpr char path[]="/app_home/output.txt";for(unsigned i=0;i<sizeof path;++i)m.write(0x1000+i,1,path[i]);
    m.write(4,4,0x44000002);m.write(8,4,0x44000002);
    Ppu p;p.pc=4;p.gpr[3]=0x1000;p.gpr[4]=0x241;p.gpr[5]=0x1100;p.gpr[6]=0666;p.gpr[11]=801;
    CHECK(proc.run(p,m,1).cpu.reason==Stop::budget && m.read(0x1100,4)==3 && proc.ram_output()->live());
    Ppu other;other.pc=8;other.gpr[11]=3;Memory other_mem(0x2000);other_mem.write(8,4,0x44000002);
    CHECK(proc.run(other,m,1).cpu.reason==Stop::model_limit && other.pc==8 && proc.ram_output()->live());
    CHECK(proc.run(p,other_mem,1).cpu.reason==Stop::model_limit && p.pc==8 && proc.ram_output()->live());
    p.gpr[3]=0;p.gpr[11]=3;CHECK(proc.run(p,m,1).cpu.reason==Stop::guest_exit && !proc.ram_output()->live());
    Lv2Process late;Ppu a;Memory ram(64);ram.write(0,4,0x38600001);
    CHECK(late.run(a,ram,1).cpu.reason==Stop::budget && !late.enable_ram_output());
}
int main(){process_and_address_space_isolation();genuine_bytes_and_reopen();no_destructive_open_before_validation();count_overlap_and_zero_length();
    faults_and_cap_transactionality();exact_capacity_and_over_limit();std::cout<<"6/6 RAM output unit cases passed\n";}
