#include "../src/homebrew.hpp"
#include <cassert>
#include <vector>
#include <iostream>
#include <filesystem>
#include <fstream>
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
int main(int argc,char** argv){using namespace homebrew;
 if(argc!=1&&argc!=2)return 2;
 const std::wstring exe=LR"(C:\Моё меню\cellseed.exe)";
 static_assert(routes.size()==10);
 static_assert(default_route_index==0);
 static_assert(route_at(default_route_index)->profile==Profile::ppu);
 static_assert(route_at(-1)==nullptr && route_at(10)==nullptr);
 static_assert(route_at(0)->budget==100000 && route_at(1)->budget==100000);
 static_assert(route_at(2)->profile==Profile::cell_ramfs && route_at(2)->budget==50000000);
 static_assert(route_at(3)->profile==Profile::cell_ramfs_150m && route_at(3)->budget==150000000);
 static_assert(route_at(0)->timeout_ms==30000 && route_at(1)->timeout_ms==30000 && route_at(2)->timeout_ms==30000);
 static_assert(route_at(3)->timeout_ms==120000);
 static_assert(std::wstring_view(route_at(3)->label)==L"CELL_LV2 · RAMFS 150M");
 static_assert(!route_at(0)->image_only&&!route_at(1)->image_only&&!route_at(2)->image_only&&!route_at(3)->image_only);
 static_assert(std::wstring_view(route_at(4)->flag)==L"--elf-preflight-cell");
 static_assert(std::wstring_view(route_at(5)->flag)==L"--elf-preflight-cell-sparse");
 static_assert(std::wstring_view(route_at(6)->flag)==L"--elf-preflight-cell-legacy-param");
 static_assert(std::wstring_view(route_at(7)->flag)==L"--elf-preflight-cell-sparse-psl1ght-param");
 static_assert(std::wstring_view(route_at(8)->flag)==L"--elf-preflight-spu");
 static_assert(std::wstring_view(route_at(9)->flag)==L"--elf-preflight-spu-legacy-name");
 static_assert(header_bytes(Profile::validate_spu)==52&&header_bytes(Profile::validate_spu_legacy)==52);
 static_assert(file_limit(Profile::validate_spu)==4u*1024u*1024u&&file_limit(Profile::validate_spu_legacy)==4u*1024u*1024u);
 for(std::size_t i=0;i<routes.size();++i)assert(route_at(static_cast<std::ptrdiff_t>(i))==route(routes[i].profile));
 const auto make_header=[](Profile prof){Header h{};h[0]=0x7f;h[1]='E';h[2]='L';h[3]='F';h[4]=2;h[5]=2;h[6]=1;h[17]=2;h[19]=21;h[23]=1;h[53]=64;
     if(is_spu(prof)){h[4]=1;h[19]=23;h[41]=52;h[53]=0;}
     else if(prof!=Profile::ppu)h[7]=0x66;
     return h;};
 unsigned format_checks=0;
 const auto tested=[&](bool ok){++format_checks;assert(ok);};
 for(auto file:{LR"(C:\Файлы с пробелами\Сумма & 3% (1).ELF)",LR"(D:\--lv2-cell-thread !.elf)",LR"(C:\漢字\例.elf)",
                LR"(D:\Owned\program.bin)",LR"(D:\Owned\program.self)",LR"(D:\Owned\program)",LR"(C:\a)"}){
    const auto check=[&](Profile prof,const wchar_t* expected,const wchar_t* limit){
        const auto h=make_header(prof);tested(local_input_path(file));
        auto args=split(command(exe,prof,file,h,h.size(),264));
        tested((args==std::vector<std::wstring>{exe,expected,file,limit}));
        tested(command(exe,prof,file,h,4,264).empty()); // only complete header generates a command
    };
    check(Profile::ppu,L"--elf",L"100000");
    check(Profile::cell_thread,L"--lv2-cell-thread",L"100000");
    check(Profile::cell_ramfs,L"--lv2-cell-page-ramfs-summary",L"50000000");
    check(Profile::cell_ramfs_150m,L"--lv2-cell-page-ramfs-summary",L"150000000");
    for(std::size_t i=4;i<routes.size();++i){
        const auto& r=routes[i];const auto h=make_header(r.profile);
        tested(r.image_only&&r.budget==0&&r.timeout_ms==normal_timeout_ms);
        tested((split(command(exe,r.profile,file,h,header_bytes(r.profile),264))==std::vector<std::wstring>{exe,r.flag,file}));
        tested(command(exe,r.profile,file,h,4,264).empty());
        tested(route_scope(r)==L"только образ · гость не запускается");
    }
    tested(command(exe,static_cast<Profile>(99),file,make_header(Profile::ppu),64,264).empty());
 }
 for(auto str:{L"",L"hi",L"a b",L"a \\",L"a\\\\",L"a\\\"b",L"\"x",L"\\\\"})
    assert((split(quote(L"C:\\core.exe")+L" "+quote(str))==std::vector<std::wstring>{L"C:\\core.exe",str}));
 // The broader picker does not broaden drive/path escapes or DOS aliases.
 for(auto file:{LR"(\\host\share\demo.elf)",LR"(\\?\C:\demo.elf)",LR"(C:\..\x.elf)",LR"(C:\demo.elf:foo.elf)",
               LR"(demo.elf)",LR"(C:\a\"q.elf)",LR"(C:\dir\)",LR"(C:\dir\\x)",LR"(C:\dir.\x)",LR"(D:\dir \x)",
               LR"(C:\NUL)",LR"(C:\nul.elf)",LR"(C:\COM1.bin)",LR"(C:\Lpt9.elf)",LR"(C:\CON .bin)",LR"(C:\COM¹.bin)",LR"(C:\conin$)",LR"(C:\AUX\program.elf)"})
    for(auto& r:routes){tested(!local_input_path(file));tested(command(exe,r.profile,file,make_header(r.profile),64,264).empty());}
 // The larger instruction budget must not relax filesystem or command-line bounds.
 const auto large_file=L"C:\\"+std::wstring(32600,L'x')+L".elf";
 const auto valid_file=LR"(D:\Тест.elf)";
 const auto cell=make_header(Profile::cell_ramfs_150m);
 tested(!local_input_path(large_file));
 tested(command(exe,Profile::cell_ramfs_150m,large_file,cell,64,264).empty());
 tested(command(std::wstring(32750,L'x'),Profile::cell_ramfs_150m,valid_file,cell,64,264).empty());
 tested(command(L"C:\\bad\".exe",Profile::cell_ramfs_150m,valid_file,cell,64,264).empty());
 auto nul_file=std::wstring(valid_file);nul_file.insert(3,1,L'\0');
 tested(command(exe,Profile::cell_ramfs_150m,nul_file,cell,64,264).empty());
 const auto ppu=make_header(Profile::ppu);
 for(auto& r:routes){
    const auto h=make_header(r.profile);
    const auto needed=header_bytes(r.profile);const auto limit=file_limit(r.profile);
    tested(classify_prefix(h,4)==Format::elf);
    tested(initial_read_size(0)==0&&initial_read_size(3)==3&&initial_read_size(4)==4&&initial_read_size(UINT64_MAX)==4);
    tested(remaining_elf_header(h,4,needed,r.profile)==needed-4&&remaining_elf_header(h,4,limit,r.profile)==needed-4);
    tested(remaining_elf_header(h,4,needed-1,r.profile)==0&&remaining_elf_header(h,4,limit+1,r.profile)==0);
    tested(!validate(h,needed,264,r.profile));tested(!validate(h,needed,limit,r.profile));
    for(std::size_t n=0;n<needed;++n){
        tested(validate(h,n,n,r.profile)!=nullptr); // actual truncated file, not just padded test array
        tested(validate(h,n,264,r.profile)!=nullptr); // unread bytes never count as a header
        tested(command(exe,r.profile,valid_file,h,n,264).empty());
    }
    tested(validate(h,65,264,r.profile)!=nullptr);tested(validate(h,needed,needed-1,r.profile)!=nullptr);
    tested(validate(h,needed,limit+1,r.profile)!=nullptr);
    auto mutate=[&](unsigned offset){
        auto bad=h;bad[offset]^=1;tested(validate(bad,needed,264,r.profile)!=nullptr);
        tested(command(exe,r.profile,valid_file,bad,needed,264).empty());
    };
    for(const auto offset:{4u,5u,6u,7u,8u,16u,17u,18u,19u,20u,21u,22u,23u})mutate(offset);
    if(is_spu(r.profile))for(const auto offset:{36u,37u,38u,39u,40u,41u})mutate(offset);
    else for(const auto offset:{52u,53u})mutate(offset);
    Header sce{};sce[0]='S';sce[1]='C';sce[2]='E';sce[3]=0;
    auto unknown=sce;unknown[3]='!';
    for(const auto len:{std::uint64_t{4},std::uint64_t{31},std::uint64_t{32},std::uint64_t{64},max_file,max_file+1,UINT64_MAX}){
        tested(classify_prefix(sce,4)==Format::sce_family);tested(classify_prefix(unknown,4)==Format::unknown);
        tested(remaining_elf_header(sce,4,len,r.profile)==0&&remaining_elf_header(unknown,4,len,r.profile)==0);
        const auto* sce_error=validate(sce,4,len,r.profile);const auto* unknown_error=validate(unknown,4,len,r.profile);
        tested(sce_error&&std::wstring_view(sce_error).find(L"SCE/SELF")!=std::wstring_view::npos);
        tested(unknown_error&&std::wstring_view(unknown_error).find(L"Неизвестная")!=std::wstring_view::npos);
        tested(sce_error&&std::wstring_view(sce_error).find(L"Гость не запущен")!=std::wstring_view::npos);
        for(auto path:{LR"(D:\Owned\image.elf)",LR"(D:\Owned\image.bin)",LR"(D:\Owned\image.self)",LR"(D:\Owned\image)"}){
            tested(command(exe,r.profile,path,sce,4,len).empty());tested(command(exe,r.profile,path,unknown,4,len).empty());
        }
    }
    for(std::size_t n=0;n<4;++n){tested(classify_prefix(sce,n)==Format::truncated_signature);tested(remaining_elf_header(sce,n,n,r.profile)==0);tested(command(exe,r.profile,valid_file,sce,n,n).empty());}
    auto wrong_abi=r.profile==Profile::ppu?cell:ppu;
    tested(command(exe,r.profile,valid_file,wrong_abi,needed,264).empty());
    const auto spu=make_header(Profile::validate_spu);
    if(!is_spu(r.profile))tested(command(exe,r.profile,valid_file,spu,64,264).empty());
    else tested(command(exe,r.profile,valid_file,cell,needed,264).empty());
 }
 // Optional public fixture directory. Run the core's pinned matrix script
 // for SHA verification and whole-image validation as documented separately.
 if(argc==2){
#ifdef _WIN32
    // The test's optional fixture directory can contain characters outside
    // the CRT ANSI code page. Use the same Win32 wide argv parser exercised
    // above, rather than losing the real path through narrow main argv.
    (void)argv;
    const auto wide_args=split(GetCommandLineW());
    if(wide_args.size()!=2)return 2;
    const auto dir=std::filesystem::path(wide_args[1]);
#else
    const auto dir=std::filesystem::path(argv[1]);
#endif
    struct Sample {const char* name;Profile profile;};
    const std::array<Sample,8> ppu_samples{{
        {"sys_event_flag.ppu.elf",Profile::validate_cell},{"sys_semaphore.ppu.elf",Profile::validate_cell},
        {"static1.elf",Profile::validate_legacy},{"rsxtimestamp.elf",Profile::validate_sparse},
        {"rsxtest.elf",Profile::validate_psl1ght},{"sputhread.elf",Profile::validate_sparse},
        {"spuparallel.elf",Profile::validate_sparse},{"spurs.elf",Profile::validate_psl1ght}
    }};
    for(const auto& sample:ppu_samples){
        const auto path=dir/sample.name;std::ifstream input(path,std::ios::binary);
        Header h{};assert(input.read(reinterpret_cast<char*>(h.data()),h.size()));
        const auto bytes=std::filesystem::file_size(path);const auto* r=route(sample.profile);
        tested(r&&r->image_only);tested(!validate(h,h.size(),bytes,sample.profile));
        tested((split(command(exe,sample.profile,valid_file,h,h.size(),bytes))==std::vector<std::wstring>{exe,r->flag,valid_file}));
        for(const auto& selected:routes)if(is_spu(selected.profile))tested(command(exe,selected.profile,valid_file,h,52,bytes).empty());
        std::cout<<sample.name<<": explicit image-only argv OK\n";
    }
    for(const auto* name:{"spu_alu.spu.elf","spu_fpu.spu.elf","spuparallel-spu.elf"}){
        const auto path=dir/name;std::ifstream input(path,std::ios::binary);
        Header h{};assert(input.read(reinterpret_cast<char*>(h.data()),h.size()));
        const auto bytes=std::filesystem::file_size(path);
        for(const auto& r:routes){
            if(is_spu(r.profile)){
                tested(r.image_only&&!validate(h,52,bytes,r.profile));
                tested((split(command(exe,r.profile,valid_file,h,52,bytes))==std::vector<std::wstring>{exe,r.flag,valid_file}));
            }else tested(command(exe,r.profile,valid_file,h,h.size(),bytes).empty());
        }
        std::cout<<name<<": both SPU image-only argv OK; all eight PPC64 routes reject\n";
    }
 }
 std::cout<<"four fixed ELF routes and six explicit image-only routes, default/selection, budget/timeout, Unicode/space/quoted argument round trips; "<<format_checks<<" format/path/command checks OK; unsupported input never yields a launch command\n";
}
