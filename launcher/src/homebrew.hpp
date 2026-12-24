#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

namespace homebrew {
enum class Profile { ppu, cell_thread, cell_ramfs, cell_ramfs_150m, validate_cell, validate_sparse, validate_legacy, validate_psl1ght, validate_spu, validate_spu_legacy };
inline constexpr std::uint64_t normal_timeout_ms=30000;
inline constexpr std::size_t default_route_index=0;
struct Route {
    Profile profile;
    const wchar_t* label;
    const wchar_t* flag;
    std::uint64_t budget;
    std::uint64_t timeout_ms;
    bool image_only=false;
};
inline constexpr std::array<Route,10> routes{{
    {Profile::ppu, L"PPU · прямой вход", L"--elf", 100000, normal_timeout_ms},
    {Profile::cell_thread, L"CELL_LV2 · TLS", L"--lv2-cell-thread", 100000, normal_timeout_ms},
    {Profile::cell_ramfs, L"CELL_LV2 · RAMFS", L"--lv2-cell-page-ramfs-summary", 50000000, normal_timeout_ms},
    {Profile::cell_ramfs_150m, L"CELL_LV2 · RAMFS 150M", L"--lv2-cell-page-ramfs-summary", 150000000, 120000},
    {Profile::validate_cell, L"Проверка · compact", L"--elf-preflight-cell", 0, normal_timeout_ms, true},
    {Profile::validate_sparse, L"Проверка · sparse", L"--elf-preflight-cell-sparse", 0, normal_timeout_ms, true},
    {Profile::validate_legacy, L"Проверка · legacy param", L"--elf-preflight-cell-legacy-param", 0, normal_timeout_ms, true},
    {Profile::validate_psl1ght, L"Проверка · PSL1GHT param", L"--elf-preflight-cell-sparse-psl1ght-param", 0, normal_timeout_ms, true},
    {Profile::validate_spu, L"Проверка · SPU strict", L"--elf-preflight-spu", 0, normal_timeout_ms, true},
    {Profile::validate_spu_legacy, L"Проверка · SPU legacy", L"--elf-preflight-spu-legacy-name", 0, normal_timeout_ms, true}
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
constexpr std::uint64_t max_spu_file=4ull*1024*1024;
inline constexpr bool is_spu(Profile p){return p==Profile::validate_spu || p==Profile::validate_spu_legacy;}
inline constexpr std::size_t header_bytes(Profile p){return is_spu(p)?52u:64u;}
inline constexpr std::uint64_t file_limit(Profile p){return is_spu(p)?max_spu_file:max_file;}

inline wchar_t lower_ascii(wchar_t c){return c>=L'A'&&c<=L'Z'?wchar_t(c+32):c;}
// The extension is never a format decision. Keep the existing absolute
// local-drive lexical restrictions; handle-level checks follow in menu.cpp.
inline bool ascii_equal(std::wstring_view a,std::wstring_view b){
    if(a.size()!=b.size())return false;
    for(std::size_t k=0;k<a.size();++k)if(lower_ascii(a[k])!=b[k])return false;
    return true;
}
inline bool reserved_dos_name(std::wstring_view part){
    // Reject DOS device aliases before opening any selected file, even
    // when an extension is present. The disk/regular-handle test remains.
    auto stem=part.substr(0,part.find(L'.'));
    while(!stem.empty()&&stem.back()==L' ')stem.remove_suffix(1);
    for(auto name:{L"con",L"prn",L"aux",L"nul",L"conin$",L"conout$",L"clock$"})
        if(ascii_equal(stem,name))return true;
    if(stem.size()==4&&(ascii_equal(stem.substr(0,3),L"com")||ascii_equal(stem.substr(0,3),L"lpt"))){
        const auto digit=stem[3];
        if((digit>=L'1'&&digit<=L'9')||digit==L'\u00b9'||digit==L'\u00b2'||digit==L'\u00b3')return true;
    }
    return false;
}
inline bool local_input_path(std::wstring_view p){
    if(p.size()<4||p.size()>32600||!(lower_ascii(p[0])>=L'a'&&lower_ascii(p[0])<=L'z')||p[1]!=L':'||p[2]!=L'\\'||p.back()==L'\\')return false;
    for(std::size_t i=3;i<p.size();++i)if(p[i]<32||std::wstring_view(L":/\"<>|?*").find(p[i])!=p.npos)return false;
    std::size_t start=3;
    while(start<p.size()){auto sep=p.find(L'\\',start);auto part=p.substr(start,sep==p.npos?p.size()-start:sep-start);
        if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' '||reserved_dos_name(part))return false;
        if(sep==p.npos)break;
        start=sep+1;}
    return true;
}
using Header=std::array<unsigned char,64>;
enum class Format { truncated_signature, elf, sce_family, unknown };
inline Format classify_prefix(const Header& b,std::size_t available) noexcept {
    if(available<4)return Format::truncated_signature;
    if(b[0]=='S'&&b[1]=='C'&&b[2]=='E'&&b[3]==0)return Format::sce_family;
    if(b[0]==0x7f&&b[1]=='E'&&b[2]=='L'&&b[3]=='F')return Format::elf;
    return Format::unknown;
}
inline std::size_t initial_read_size(std::uint64_t len) noexcept {
    return len<4?static_cast<std::size_t>(len):4u;
}
// Only a candidate plaintext ELF of an allowed size is read beyond its
// signature. No payload, nested header, or offsets are read by the menu.
inline std::size_t remaining_elf_header(const Header& b,std::size_t available,std::uint64_t len,Profile mode) noexcept {
    const auto needed=header_bytes(mode);
    return route(mode)&&available==4&&classify_prefix(b,available)==Format::elf&&len>=needed&&len<=file_limit(mode)?needed-available:0u;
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
inline const wchar_t* validate(const Header& b,std::size_t available,std::uint64_t len,Profile mode){
    if(available>b.size()||available>len||available<initial_read_size(len))return L"Не удалось полностью прочитать сигнатуру файла. Гость не запущен.";
    switch(classify_prefix(b,available)){
    case Format::truncated_signature:return L"Сигнатура исполняемого файла неполная. Гость не запущен.";
    case Format::sce_family:return L"Обнаружена сигнатура SCE/SELF. Контейнер не проверен и не поддерживается. Гость не запущен.";
    case Format::unknown:return L"Неизвестная сигнатура. Поддерживается только открытый plaintext ELF. Гость не запущен.";
    case Format::elf:break;
    }
    if(!route(mode))return L"Сначала выберите профиль ELF. Гость не запущен.";
    const auto needed=header_bytes(mode);
    if(len<needed)return is_spu(mode)?L"Неполный заголовок ELF32. Гость не запущен.":L"Неполный заголовок ELF64. Гость не запущен.";
    if(len>file_limit(mode))return is_spu(mode)?L"Лимит SPU ELF-файла: 4 МиБ. Гость не запущен.":L"Лимит ELF-файла: 64 МиБ. Гость не запущен.";
    if(available<needed)return L"Не удалось полностью прочитать заголовок ELF. Гость не запущен.";
    if(is_spu(mode)){
        // Static SPU ELF32 ABI exactly matches the existing loader header gate.
        // Notes, program/section tables and all body validation remain CLI-only.
        if(b[4]!=1||b[5]!=2||b[6]!=1||b[7]||b[8]||b[16]||b[17]!=2||b[18]||b[19]!=23||
           b[20]||b[21]||b[22]||b[23]!=1||b[36]||b[37]||b[38]||b[39]||b[40]||b[41]!=52)
            return L"Нужен ELF32, big-endian, static SPU ET_EXEC v1, ABI 0, flags 0. Гость не запущен.";
        return nullptr;
    }
    if(b[4]!=2||b[5]!=2||b[6]!=1||b[16]!=0||b[17]!=2||b[18]!=0||b[19]!=21||
       b[20]||b[21]||b[22]||b[23]!=1||b[52]||b[53]!=64)return L"Нужен ELF64, big-endian, PPC64 ET_EXEC v1. Для SPU выберите отдельную проверку образа. Гость не запущен.";
    if(mode!=Profile::ppu&&(b[7]!=0x66||b[8]!=0))return L"Нужен CELL_LV2 ELF (ABI 0x66, версия 0) с TLS. Гость не запущен.";
    if(mode==Profile::ppu&&(b[7]||b[8]))return L"Профиль PPU принимает System V ELF с прямой точкой входа (ABI 0). Для компактного CELL_LV2 выберите профиль TLS. Гость не запущен.";
    return nullptr;
}
// Description is explicit for both display and log; image-only is never
// described as an execution budget or successful guest boot.
inline std::wstring route_scope(const Route& r){
    return r.image_only?L"только образ · гость не запускается":L"до "+std::to_wstring(r.budget)+L" инструкций";
}
// A lexical filename (including .elf) alone cannot produce a launch
// command. The held file's complete compatible header is required here
// as well as in the dialog; the child CLI still validates the entire ELF.
inline std::wstring command(std::wstring_view exe,Profile mode,std::wstring_view chosen,
    const Header& header,std::size_t available,std::uint64_t len){
    if(exe.empty()||exe.find(L'"')!=exe.npos||exe.find(L'\0')!=exe.npos||!local_input_path(chosen)||validate(header,available,len,mode))return {};
    const auto* r=route(mode);
    if(!r)return {};
    auto cmd=quote(exe)+L" "+r->flag+L" "+quote(chosen);
    if(!r->image_only)cmd+=L" "+std::to_wstring(r->budget);
    return cmd.size()<32767?cmd:std::wstring{};
}
}
