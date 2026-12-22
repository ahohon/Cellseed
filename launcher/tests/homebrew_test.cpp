#include "../src/homebrew.hpp"
#include <cassert>
#include <vector>
#include <iostream>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#endif
namespace {
std::vector<std::wstring> split(const std::wstring& cmd){
#ifdef _WIN32
    int n=0;auto args=CommandLineToArgvW(cmd.c_str(),&n);assert(args);std::vector<std::wstring> out(args,args+n);LocalFree(args);return out;
#else
    std::vector<std::wstring> out;std::size_t i=0;
    while(i<cmd.size()){
        while(i<cmd.size()&&cmd[i]==L' ')++i;
        if(i==cmd.size())break;
        std::wstring word;bool quoted=false;
        while(i<cmd.size()&&(quoted||cmd[i]!=L' ')){
            std::size_t sl=0;while(i<cmd.size()&&cmd[i]==L'\\'){++i;++sl;}
            if(i<cmd.size()&&cmd[i]==L'"'){word.append(sl/2,L'\\');if(sl%2)word+=L'"';else quoted=!quoted;++i;}
            else {word.append(sl,L'\\');if(i<cmd.size()&&(quoted||cmd[i]!=L' '))word+=cmd[i++];}
        }
        assert(!quoted);out.push_back(word);
    }return out;
#endif
}
}
int main(){using namespace homebrew;
 const std::wstring exe=LR"(C:\Моё меню\cellseed.exe)";
 static_assert(routes.size()==4);
 static_assert(default_route_index==0);
 static_assert(route_at(default_route_index)->profile==Profile::ppu);
 static_assert(route_at(-1)==nullptr && route_at(4)==nullptr);
 static_assert(route_at(0)->budget==100000 && route_at(1)->budget==100000);
 static_assert(route_at(2)->profile==Profile::cell_ramfs && route_at(2)->budget==50000000);
 static_assert(route_at(3)->profile==Profile::cell_ramfs_150m && route_at(3)->budget==150000000);
 static_assert(route_at(0)->timeout_ms==30000 && route_at(1)->timeout_ms==30000 && route_at(2)->timeout_ms==30000);
 static_assert(route_at(3)->timeout_ms==120000);
 static_assert(std::wstring_view(route_at(3)->label)==L"CELL_LV2 · RAMFS 150M");
 for(std::size_t i=0;i<routes.size();++i)assert(route_at(static_cast<std::ptrdiff_t>(i))==route(routes[i].profile));
 for(auto file:{LR"(C:\Файлы с пробелами\Сумма & 3% (1).ELF)",LR"(D:\--lv2-cell-thread !.elf)",LR"(C:\漢字\例.elf)"}){
    const auto check=[&](Profile prof,const wchar_t* expected,const wchar_t* limit){
        auto args=split(command(exe,prof,file));
        assert((args==std::vector<std::wstring>{exe,expected,file,limit}));
    };
    check(Profile::ppu,L"--elf",L"100000");
    check(Profile::cell_thread,L"--lv2-cell-thread",L"100000");
    check(Profile::cell_ramfs,L"--lv2-cell-page-ramfs-summary",L"50000000");
    check(Profile::cell_ramfs_150m,L"--lv2-cell-page-ramfs-summary",L"150000000");
    assert(command(exe,static_cast<Profile>(99),file).empty());
 }
 for(auto s:{L"",L"hi",L"a b",L"a \\",L"a\\\\",L"a\\\"b",L"\"x",L"\\\\"})
    assert((split(quote(L"C:\\core.exe")+L" "+quote(s))==std::vector<std::wstring>{L"C:\\core.exe",s}));
 for(auto p:{LR"(\\host\share\demo.elf)",LR"(\\?\C:\demo.elf)",LR"(C:\..\x.elf)",LR"(C:\demo.elf:foo.elf)",LR"(C:\e.iso)",LR"(C:\EBOOT.BIN)",LR"(C:\sample.self)",LR"(demo.elf)",LR"(C:\a\"q.elf)"})
    for(auto& r:routes)assert(command(exe,r.profile,p).empty());
 // The larger instruction budget must not relax filesystem or command-line bounds.
 const auto large_file=L"C:\\"+std::wstring(32600,L'x')+L".elf";
 const auto valid_file=LR"(D:\Тест.elf)";
 assert(!local_elf_path(large_file));
 assert(command(exe,Profile::cell_ramfs_150m,large_file).empty());
 assert(command(std::wstring(32750,L'x'),Profile::cell_ramfs_150m,valid_file).empty());
 assert(command(L"C:\\bad\".exe",Profile::cell_ramfs_150m,valid_file).empty());
 auto nul_file=std::wstring(valid_file);nul_file.insert(3,1,L'\0');
 assert(command(exe,Profile::cell_ramfs_150m,nul_file).empty());
 std::array<unsigned char,64> h{};h[0]=0x7f;h[1]='E';h[2]='L';h[3]='F';h[4]=2;h[5]=2;h[6]=1;h[17]=2;h[19]=21;h[23]=1;h[53]=64;
 assert(!validate(h,264,Profile::ppu));assert(validate(h,63,Profile::ppu));assert(validate(h,max_file+1,Profile::ppu));
 assert(validate(h,64,Profile::cell_ramfs));assert(validate(h,64,Profile::cell_ramfs_150m));
 assert(validate(h,64,Profile::cell_thread));h[7]=0x66;assert(!validate(h,264,Profile::cell_thread));assert(validate(h,264,Profile::ppu));
 assert(!validate(h,264,Profile::cell_ramfs));assert(validate(h,max_file+1,Profile::cell_ramfs));
 assert(!validate(h,264,Profile::cell_ramfs_150m));assert(!validate(h,max_file,Profile::cell_ramfs_150m));
 assert(validate(h,63,Profile::cell_ramfs_150m));assert(validate(h,max_file+1,Profile::cell_ramfs_150m));
 assert(validate(h,264,static_cast<Profile>(99)));
 h[8]=1;assert(validate(h,264,Profile::cell_ramfs));assert(validate(h,264,Profile::cell_ramfs_150m));h[8]=0;
 h[4]=1;assert(validate(h,264,Profile::cell_thread));assert(validate(h,264,Profile::cell_ramfs_150m));h[4]=2;h[0]='S';assert(validate(h,264,Profile::cell_thread));assert(validate(h,264,Profile::cell_ramfs_150m));
 std::cout<<"four fixed ELF routes, default/selection, budget/timeout, Unicode/space/quoted argument round trips, header/size/local-only gates: OK\n";
}
