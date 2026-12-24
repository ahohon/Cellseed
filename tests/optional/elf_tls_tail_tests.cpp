#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
std::size_t checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U a=0x25000,n=0x20,offset=0x4000,ph=0xc00,load=ph+5*56,tls=ph+4*56;
void put(Bytes& b,U at,unsigned len,U v){for(unsigned i=0;i<len;++i)b[at+i]=static_cast<std::uint8_t>(v>>(8*(len-1-i)));}
void actual(const Bytes& b){
    Memory mem(32u<<20);mem.write(a+n,8,0xdeadbeefcafebabeull);mem.write(a+n+8,4,0x88776655);mem.write(a-4,4,0x11223344);
    const auto e=load_elf(b,mem,{.cell_thread=true});if(!e)std::cerr<<e.error<<'\n';CHECK(e && e.tls && !mem.has_sparse_image());
    CHECK(e.entry==0x18000 && e.toc==0x1354 && e.tls->va==a+n && e.tls->filesz==0 && e.tls->memsz==12);
    for(U i=0;i<n;++i)CHECK(mem.read(a+i,1)==0xa0+i);
    CHECK(mem.read(a+n,8)==0xdeadbeefcafebabeull && mem.read(a+n+8,4)==0x88776655 && mem.read(a-4,4)==0x11223344);
    // The TLS template is not an ordinary allocated/initialized guest span.
    CHECK(mem.data_prefix(a,n+16,false)==n && mem.data_prefix(a,n+16,true)==n && !mem.data_prefix(a+n,1,false) && !mem.valid_output(a+n,4));
    Lv2Process proc(e.tls);const auto err=proc.imports().bind(b,mem);if(!err.empty())std::cerr<<err<<'\n';CHECK(err.empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    mem.write(CellTls::data-4,4,0xccdd0011);mem.write(CellTls::data+12,4,0xaabb1122);
    U retired=0;Lv2Result r{};bool saw=false;
    while(retired<1000){
        r=proc.run(p,mem,1);retired+=r.cpu.retired;
        if(!saw && proc.tls_ready()){
            saw=true;CHECK(mem.read(CellTls::data,8)==0 && mem.read(CellTls::data+8,4)==0 && p.gpr[13]==CellTls::tp);
            CHECK(mem.read(CellTls::data-4,4)==0xccdd0011 && mem.read(CellTls::data+12,4)==0xaabb1122);
            CHECK(mem.read(a+n,8)==0xdeadbeefcafebabeull && mem.read(a+n+8,4)==0x88776655);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(saw && r.cpu.reason==Stop::guest_exit && r.exit_status==0 && proc.import_calls()==1);
    CHECK(mem.read(CellTls::data,4)==5 && mem.read(CellTls::data+4,4)==5 && mem.read(CellTls::data+8,4)==0);
    CHECK(mem.read(a+n,8)==0xdeadbeefcafebabeull && mem.read(a+n+8,4)==0x88776655);
    std::cout<<"Authored pure .tbss end-of-load ELF guest exit0, PPU retired="<<retired<<" imports="<<proc.import_calls()<<"; init zeroes 12 bytes, source unmodified\n";
}
void refuse(const Bytes& b,const char* label,ElfOptions opts={.cell_thread=true}){
    Memory mem(32u<<20);mem.write(a,8,0x1234567887654321ull);mem.write(0x18000,8,0xaa55aa5522446688ull);
    mem.set_image_readable({{0x800,16}});mem.set_image_writable({{0x800,16}});
    auto e=load_elf(b,mem,opts);CHECK(!e && !mem.has_sparse_image() && mem.read(a,8)==0x1234567887654321ull && mem.read(0x18000,8)==0xaa55aa5522446688ull);
    CHECK(mem.data_prefix(0x800,16,false)==16 && mem.valid_output(0x800,4) && !mem.valid_output(a,4));
    std::cout<<"REFUSED "<<label<<": "<<e.error<<"\n";
}
void refuses(const Bytes& original){
    auto bad=[&](const char* label,auto mutate){auto b=original;mutate(b);refuse(b,label);};
    refuse(original,"ordinary noncompact profile",{});
    bad("wrong tail VA",[](auto& b){put(b,tls+16,8,a+n+16);});
    bad("wrong aligned tail file cursor",[](auto& b){put(b,tls+8,8,offset+n-16);});
    bad("nonzero initialization outside file-backed load",[](auto& b){b.push_back(1);put(b,tls+32,8,1);});
    bad("tail inside insufficient ordinary BSS",[](auto& b){put(b,load+40,8,n+4);});
    bad("read-only tail segment",[](auto& b){put(b,load+4,4,4);});
    bad("executable tail segment",[](auto& b){put(b,load+4,4,7);});
    bad("malformed TLS alignment",[](auto& b){put(b,tls+48,8,3);});
    bad("misaligned TLS VA",[](auto& b){put(b,tls+16,8,a+n+1);});
    bad("tail aliases reserved TLS instance",[](auto& b){const U start=CellTls::region-n;put(b,load+16,8,start);put(b,load+24,8,start);put(b,load+48,8,16);put(b,tls+16,8,CellTls::region);put(b,tls+24,8,CellTls::region);});
    bad("oversized TLS instance",[](auto& b){put(b,tls+40,8,CellTls::end-CellTls::data+1);});
    bad("out-of-range tail segment",[](auto& b){const U start=(32u<<20)-n;put(b,load+16,8,start);put(b,load+24,8,start);put(b,tls+16,8,start+n);put(b,tls+24,8,start+n);});
    bad("invalid file range",[](auto& b){put(b,load+32,8,n+16);put(b,load+40,8,n+16);});
    bad("duplicate TLS header",[](auto& b){put(b,load,4,7);});
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());const Bytes b{std::istreambuf_iterator<char>(in),{}};
    actual(b);refuses(b);std::cout<<"Compact ELF pure .tbss boundary checks="<<checks<<" PASS; no protected executable support\n";
}
