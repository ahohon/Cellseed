#include "cellseed/ram_output.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>
using namespace cellseed;using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T{
    static constexpr U path=0x1000,fd=Memory::initial_sp-0x20,count=fd-0x10,data=0x1300;
    static constexpr U fault=0xffffffff8001000dull,bad=0xffffffff8001002aull;
    Memory m{0x3000};Ppu p;RamOutput f{RamOutput::Profile::rsxtimestamp_append};
    T(){CHECK(m.map_main_stack());m.set_image_readable({{0x1000,0x400}});m.set_image_writable({{0x1300,0x100}});
        name("/dev_hdd0/tmp/rsxtimestamp.log");m.write(fd,4,0xbadf00d);m.write(count,8,UINT64_MAX);m.write(data,8,0x41ff001b420a0d43ull);}
    void name(std::string_view s){for(size_t i=0;i<s.size();++i)m.write(path+i,1,static_cast<unsigned char>(s[i]));m.write(path+s.size(),1,0);}
    Stop call(unsigned n,U a=0,U b=0,U c=0,U d=0,U e=0,U g=0){p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;p.gpr[7]=e;p.gpr[8]=g;return f.syscall(n,p,m);}
    Stop open(){return call(801,path,0x441,fd,0644);}
    Stop wr(U a,U b,U n,U o=count){return call(803,a,b,n,o);}
    void opened(){CHECK(open()==Stop::running&&!p.gpr[3]&&m.read(fd,4)==3&&f.live()&&f.exists()&&f.opens()==1);}
};

int main(){
    {T t;CHECK(t.f.enable_virtual_chmod()&&!t.f.enable_virtual_chmod());
     CHECK(t.call(834,T::path,0644)==Stop::model_limit&&!t.f.exists()&&!t.f.mode()&&!t.f.chmods());
     t.opened();CHECK(t.f.mode()==0644);CHECK(t.wr(3,T::data,8)==Stop::running&&!t.p.gpr[3]);
     const auto old_count=t.m.read(T::count,8),old_fd=t.m.read(T::fd,4);
     CHECK(t.call(834,T::path,0644)==Stop::running&&!t.p.gpr[3]&&t.f.chmods()==1&&t.f.mode()==0644&&t.f.live()&&
        t.f.opens()==1&&t.f.writes()==1&&t.f.bytes().size()==8&&t.m.read(T::count,8)==old_count&&t.m.read(T::fd,4)==old_fd);
     CHECK(t.call(834,T::path,0644)==Stop::running&&!t.p.gpr[3]&&t.f.chmods()==2);
     CHECK(t.call(804,3)==Stop::running&&!t.f.live()&&t.call(834,T::path,0644)==Stop::model_limit&&t.f.chmods()==2);
     CHECK(t.open()==Stop::running&&t.f.mode()==0644&&t.f.bytes().size()==8&&t.f.chmods()==2);}
    {T t;t.opened();CHECK(!t.f.enable_virtual_chmod()&&t.call(834,T::path,0644)==Stop::unhandled_syscall&&!t.f.chmods());}
    {RamOutput old;CHECK(!old.enable_virtual_chmod());T t;CHECK(old.syscall(834,t.p,t.m)==Stop::unhandled_syscall);}
    for(auto path:{"/app_home/output.txt","/dev_hdd0/tmp/rsxtimestamp.log.bak","/dev_hdd0/tmp/../tmp/rsxtimestamp.log","/dev_hdd0/tmp/","/dev_hdd0/tmp/RSXTIMESTAMP.LOG"}){
      T t;CHECK(t.f.enable_virtual_chmod());t.opened();CHECK(t.wr(3,T::data,3)==Stop::running);
      t.name(path);const auto r=t.call(834,T::path,0644);
      CHECK(r==Stop::model_limit&&t.p.gpr[3]==T::path&&t.f.mode()==0644&&!t.f.chmods()&&t.f.live()&&t.f.bytes().size()==3);
    }
    for(U mode:{0ull,0600ull,0666ull,0777ull,0100644ull,0x1000001a4ull,0xffffffffffffffffull}){
      T t;CHECK(t.f.enable_virtual_chmod());t.opened();const auto r=t.call(834,T::path,mode);
      CHECK(r==Stop::model_limit&&t.p.gpr[3]==T::path&&t.f.mode()==0644&&!t.f.chmods()&&t.f.live()&&t.f.bytes().empty());
    }
    for(U path:{0ull,0x1400ull,0x100000000ull}){
      T t;CHECK(t.f.enable_virtual_chmod());t.opened();const auto r=t.call(834,path,0644);
      CHECK(r==Stop::running&&t.p.gpr[3]==T::fault&&!t.f.chmods()&&t.f.mode()==0644&&t.f.live());
    }
    {T t;CHECK(t.f.enable_virtual_chmod());t.opened();for(unsigned i=0;i<256;++i)t.m.write(T::path+i,1,'X');
     CHECK(t.call(834,T::path,0644)==Stop::model_limit&&t.f.mode()==0644&&!t.f.chmods());}
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_virtual_chmod()&&p.enable_ram_output()&&!p.enable_rsxtimestamp_virtual_chmod());}
    std::cout<<"bounded rsxtimestamp virtual chmod checks="<<checks<<"\n";
}
