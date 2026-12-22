#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace homebrew {
enum class Profile { ppu, cell_thread, cell_ramfs, cell_ramfs_150m };
inline constexpr std::uint64_t normal_timeout_ms=30000;
inline constexpr std::size_t default_route_index=0;
struct Route {
    Profile profile;
    const wchar_t* label;
    const wchar_t* flag;
    std::uint64_t budget;
    std::uint64_t timeout_ms;
};
inline constexpr std::array<Route,4> routes{{
    {Profile::ppu, L"PPU · прямой вход", L"--elf", 100000, normal_timeout_ms},
    {Profile::cell_thread, L"CELL_LV2 · TLS", L"--lv2-cell-thread", 100000, normal_timeout_ms},
    {Profile::cell_ramfs, L"CELL_LV2 · RAMFS", L"--lv2-cell-page-ramfs-summary", 50000000, normal_timeout_ms},
    {Profile::cell_ramfs_150m, L"CELL_LV2 · RAMFS 150M", L"--lv2-cell-page-ramfs-summary", 150000000, 120000}
}};
inline constexpr const Route* route_at(std::ptrdiff_t selection) {
    return selection>=0 && static_cast<std::size_t>(selection)<routes.size()
        ? &routes[static_cast<std::size_t>(selection)] : nullptr;
}
inline constexpr const Route* route(Profile p) {
    for (const auto& r:routes) if (r.profile==p) return &r;
    return nullptr;
}
constexpr std::uint64_t max_file=64ull*1024*1024;
inline wchar_t lower_ascii(wchar_t c){return c>=L'A'&&c<=L'Z'?wchar_t(c+32):c;}
inline bool local_elf_path(std::wstring_view p){
    if(p.size()<7||p.size()>32600||!(lower_ascii(p[0])>=L'a'&&lower_ascii(p[0])<=L'z')||p[1]!=L':'||p[2]!=L'\\')return false;
    for(std::size_t i=3;i<p.size();++i)if(p[i]<32||std::wstring_view(L":/\"<>|?*").find(p[i])!=p.npos)return false;
    std::size_t start=3;
    while(start<p.size()){auto sep=p.find(L'\\',start);auto part=p.substr(start,sep==p.npos?p.size()-start:sep-start);
        if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' ')return false;
        if(sep==p.npos)break;
        start=sep+1;}
    auto i=p.size()-4;return p[i]==L'.'&&lower_ascii(p[i+1])==L'e'&&lower_ascii(p[i+2])==L'l'&&lower_ascii(p[i+3])==L'f';
}
// Full CRT argument quoting, including quotes and a trailing run of backslashes.
inline std::wstring quote(std::wstring_view s){
    std::wstring out=L"\"";std::size_t bs=0;
    for(auto c:s){
        if(c==L'\\'){++bs;continue;}
        if(c==L'"')out.append(bs*2+1,L'\\');else out.append(bs,L'\\');
        bs=0;out+=c;
    }
    out.append(bs*2,L'\\');out+=L'"';return out;
}
inline std::wstring command(std::wstring_view exe,Profile mode,std::wstring_view chosen){
    if(exe.empty()||exe.find(L'"')!=exe.npos||exe.find(L'\0')!=exe.npos||!local_elf_path(chosen))return {};
    const auto* r=route(mode);
    if(!r)return {};
    auto cmd=quote(exe)+L" "+r->flag+L" "+quote(chosen)+L" "+std::to_wstring(r->budget);
    return cmd.size()<32767?cmd:std::wstring{};
}
inline const wchar_t* validate(const std::array<unsigned char,64>& b,std::uint64_t len,Profile mode){
    if(len<64||len>max_file)return L"Разрешены файлы от 64 байт до 64 МиБ.";
    if(b[0]!=0x7f||b[1]!='E'||b[2]!='L'||b[3]!='F')return L"Это не открытый ELF. Защищённые форматы и образы дисков не принимаются.";
    if(b[4]!=2||b[5]!=2||b[6]!=1||b[16]!=0||b[17]!=2||b[18]!=0||b[19]!=21||
       b[20]||b[21]||b[22]||b[23]!=1||b[52]||b[53]!=64)return L"Нужен ELF64, big-endian, PPC64 ET_EXEC v1. SPU и ELF других платформ не поддерживаются.";
    if(!route(mode))return L"Сначала выберите профиль ELF.";
    if(mode!=Profile::ppu&&(b[7]!=0x66||b[8]!=0))return L"Нужен CELL_LV2 ELF (ABI 0x66, версия 0) с TLS.";
    if(mode==Profile::ppu&&(b[7]||b[8]))return L"Профиль PPU принимает System V ELF с прямой точкой входа (ABI 0). Для компактного CELL_LV2 выберите профиль TLS.";
    return nullptr;
}
}
