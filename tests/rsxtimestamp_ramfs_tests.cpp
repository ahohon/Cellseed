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
    {T t;t.m.write(T::fd-4,4,0xdeadbeef);t.m.write(T::fd+4,4,0xcafefeed);t.opened();
     CHECK(t.m.read(T::fd-4,4)==0xdeadbeef && t.m.read(T::fd+4,4)==0xcafefeed);
     CHECK(t.wr(3,T::data,8)==Stop::running&&!t.p.gpr[3]&&t.m.read(T::count,8)==8);
     CHECK(t.call(804,3)==Stop::running&&!t.f.live());CHECK(t.open()==Stop::running&&t.f.bytes().size()==8&&t.f.opens()==2);
     CHECK(t.wr(3,T::data+3,2)==Stop::running&&!t.p.gpr[3]&&t.m.read(T::count,8)==2);
     std::ostringstream s;t.f.print_capture(s);CHECK(s.str()=="lv2.ramfs.path=/dev_hdd0/tmp/rsxtimestamp.log exists=1 open=1 bytes=10 opens=2 writes=2 closes=1\nlv2.ramfs.data_hex=41ff001b420a0d431b42\n");
     CHECK(t.call(802,3)==Stop::unhandled_syscall&&t.f.bytes().size()==10);
     CHECK(t.call(818,3)==Stop::unhandled_syscall&&t.f.bytes().size()==10);
     t.f.process_terminated();CHECK(!t.f.live()&&t.f.bytes().size()==10);}
    for(auto path:{"/app_home/output.txt","/dev_hdd0/tmp/rsxtimestamp.log.bak","/dev_hdd0/tmp/../tmp/rsxtimestamp.log","/dev_hdd0/tmp/","/dev_hdd0/tmp/RSXTIMESTAMP.LOG","C:/tmp/rsxtimestamp.log"}){
      T t;t.name(path);const auto ret=t.open();CHECK(ret==Stop::model_limit&&!t.f.exists()&&!t.f.live()&&t.m.read(T::fd,4)==0xbadf00d);}
    for(unsigned i=0;i<16;++i){
      T t;t.opened();CHECK(t.wr(3,T::data,5)==Stop::running);
      if(i!=15)CHECK(t.call(804,3)==Stop::running);
      t.m.write(T::fd,4,0x12345678);
      U path=T::path,flags=0x441,fd=T::fd,mode=0644,arg=0,n=0;auto expected=Stop::model_limit;
      switch(i){
      case 0:flags=0x241;break;case 1:flags=0x41;break;case 2:flags=0x442;break;case 3:flags=0x100000441ull;break;
      case 4:mode=0666;break;case 5:mode=0x1000001a4ull;break;case 6:arg=1;break;case 7:n=1;break;
      case 8:fd=0x1300;break;case 9:fd=0x1000;break;case 10:fd=Memory::stack_end;break;
      case 11:fd++;expected=Stop::running;break;case 12:path=0;expected=Stop::running;break;
      case 13:path=0x1400;expected=Stop::running;break;case 14:path+=1ull<<32;expected=Stop::running;break;
      case 15:break;
      }
      const auto r=t.call(801,path,flags,fd,mode,arg,n);
      CHECK(r==expected&&t.m.read(T::fd,4)==0x12345678&&t.f.bytes().size()==5&&t.f.opens()==1&&t.f.writes()==1&&
        t.f.bytes()[0]==0x41&&t.f.bytes()[4]==0x42&&t.f.live()==(i==15));
      if(expected==Stop::running)CHECK(t.p.gpr[3]==T::fault);
    }
    {T t;t.opened();const auto heap=t.m.allocate_pages(RamOutput::capacity,65536);CHECK(heap);
     t.m.write(heap,1,0x91);t.m.write(heap+RamOutput::capacity-1,1,0x62);
     CHECK(t.wr(3,heap,RamOutput::capacity)==Stop::running && t.f.bytes().size()==RamOutput::capacity);
     CHECK(t.call(804,3)==Stop::running&&t.open()==Stop::running&&t.f.bytes().size()==RamOutput::capacity);
     t.m.write(T::count,8,UINT64_MAX);CHECK(t.wr(3,T::data,1)==Stop::model_limit &&
       t.m.read(T::count,8)==UINT64_MAX&&t.f.bytes().front()==0x91&&t.f.bytes().back()==0x62&&
       t.f.bytes().size()==RamOutput::capacity&&t.f.writes()==1);
     CHECK(std::all_of(t.f.bytes().begin()+1,t.f.bytes().end()-1,[](auto b){return b==0;}));}
    {T t;RamOutput other;CHECK(t.open()==Stop::running&&!other.exists());t.p.gpr[3]=T::path;t.p.gpr[4]=0x441;t.p.gpr[5]=T::fd;t.p.gpr[6]=0644;CHECK(other.syscall(801,t.p,t.m)==Stop::model_limit);CHECK(!other.exists());}
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_ram_output()&&p.enable_ram_output()&&!p.enable_rsxtimestamp_ram_output());}
    {T t;t.opened();CHECK(t.wr(3,T::data,8)==Stop::running);t.m.write(T::count,8,UINT64_MAX);
     CHECK(t.wr(4,T::data,1)==Stop::running&&t.p.gpr[3]==T::bad&&t.m.read(T::count,8)==0&&t.f.bytes().size()==8);
     CHECK(t.wr(3,T::data+0xff,2)==Stop::running&&t.p.gpr[3]==T::fault&&t.f.bytes().size()==8);
     CHECK(t.wr(3,T::data,1,T::path)==Stop::running&&t.p.gpr[3]==T::fault&&t.f.bytes().size()==8);}
    {Lv2Process proc(CellTls{});CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&
         proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock()&&proc.enable_mmapper_memory_object()&&
         proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_rsxtimestamp_ram_output());
     CHECK(!proc.enable_ram_output()&&!proc.enable_rsxtimestamp_ram_output());
     T t;t.m.write(0x2000,4,0x44000002);t.p.pc=0x2000;t.p.gpr[11]=801;t.p.gpr[3]=T::path;t.p.gpr[4]=0x441;t.p.gpr[5]=T::fd;t.p.gpr[6]=0644;
     CHECK(proc.run(t.p,t.m,1).cpu.reason==Stop::model_limit&&!proc.ram_output()->exists()&&t.m.read(T::fd,4)==0xbadf00d);}
    std::cout<<"bounded rsxtimestamp append RAMFS checks="<<checks<<"\n";
}
