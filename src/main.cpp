#include "cellseed/cpu.hpp"
#include "cellseed/demo_scheduler.hpp"
#include "cellseed/dma.hpp"
#include "cellseed/elf.hpp"
#include "cellseed/gcm_user_fifo.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/sha256.hpp"
#include "cellseed/sparse_startup.hpp"
#include "cellseed/mfc.hpp"
#include "cellseed/spu_elf.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <memory>
#endif

namespace {
using namespace cellseed;
using clock_type = std::chrono::steady_clock;
constexpr std::uint64_t default_budget = 1'000'000;
constexpr std::size_t ppu_ram = 32 * 1024 * 1024;

void print(const Result& r) {
    std::cout << "stop=" << name(r.reason) << " pc=0x" << std::hex << r.pc << " opcode=0x"
              << std::setw(8) << std::setfill('0') << r.opcode << std::dec << " retired=" << r.retired;
    if (r.reason == Stop::signal) std::cout << " signal=" << r.detail;
    if (r.reason == Stop::channel_fault || r.reason == Stop::channel_wait) std::cout << " channel=" << r.detail;
    std::cout << '\n';
}

void print_tty(std::span<const TtyByte> captured) {
    constexpr std::size_t preview_limit=256;
    constexpr char hex[]="0123456789abcdef";
    std::array<std::size_t,16> counts{};
    for(const auto b:captured) ++counts[b.channel];
    for(std::size_t ch=0;ch<counts.size();++ch) {
        if(!counts[ch]) continue;
        std::cout << "lv2.tty.channel=" << ch << " bytes=" << counts[ch] << " text=\"";
        std::size_t shown=0;
        for(const auto b:captured) {
            if(b.channel!=ch) continue;
            if(shown==preview_limit) break;
            ++shown;
            const auto c=b.value;
            switch(c) {
            case '\n': std::cout<<"\\n";break;
            case '\r': std::cout<<"\\r";break;
            case '\t': std::cout<<"\\t";break;
            case '\\': std::cout<<"\\\\";break;
            case '"': std::cout<<"\\\"";break;
            default:
                if(c>=32 && c<=126) std::cout.put(static_cast<char>(c));
                else std::cout<<"\\x"<<hex[c>>4]<<hex[c&15];
            }
        }
        std::cout << '"';
        if(shown<counts[ch]) std::cout << " omitted=" << counts[ch]-shown;
        std::cout << '\n';
    }
}

bool parse(std::string_view s, std::uint64_t& value) {
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    return error == std::errc{} && end == s.data() + s.size() && value > 0;
}
std::filesystem::path input_path(const char* path) {
#ifdef _WIN32
    // File commands above the loader always take their (only) input at argv[2].
    // The CRT narrow argv loses filenames outside the system ANSI code page.
    (void)path;
    int argcw=0;auto raw=CommandLineToArgvW(GetCommandLineW(),&argcw);
    if(!raw)throw std::runtime_error("cannot get original UTF-16 arguments");
    struct FreeArgs { void operator()(wchar_t** p) const noexcept {(void)LocalFree(p);} };
    const std::unique_ptr<wchar_t*,FreeArgs> args(raw);
    if(argcw<3)throw std::runtime_error("missing Unicode input filename");
    std::wstring chosen=raw[2];
    if(chosen.size()>=248 && chosen.size()>=3 && chosen[1]==L':' && chosen[2]==L'\\')
        chosen=L"\\\\?\\"+chosen;
    return std::filesystem::path(chosen);
#else
    return std::filesystem::path(path);
#endif
}
enum class InputProfile { ppu_elf, spu_elf, sparse_pin, spu_raw };
std::vector<std::uint8_t> read_file(const std::filesystem::path& path, std::size_t max, InputProfile profile) {
    std::error_code ec;
    if(!std::filesystem::is_regular_file(path,ec) || ec)throw std::runtime_error("cannot open input");
    std::ifstream in;
    // Same stream for classification and any admitted body read. Request
    // unbuffered I/O before open so rejected signatures need only 4 bytes.
    in.rdbuf()->pubsetbuf(nullptr,0);
    in.open(path,std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open input");
    const auto n = in.tellg();
    if (n <= 0 || static_cast<std::uintmax_t>(n) > max) throw std::runtime_error("input size outside allowed range");
    const auto size=static_cast<std::size_t>(n);
    std::array<std::uint8_t,4> prefix{};
    const auto prefix_size=std::min(prefix.size(),size);
    in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(prefix.data()),static_cast<std::streamsize>(prefix_size)))
        throw std::runtime_error("incomplete input read");
    const bool sce=prefix_size==4 && prefix==std::array<std::uint8_t,4>{'S','C','E',0};
    const bool elf=prefix_size==4 && prefix==std::array<std::uint8_t,4>{0x7f,'E','L','F'};
    // No guest or file-sized allocation for a rejected magic. Keep the
    // existing PPU loader diagnostics and exact pinned-route refusal.
    if(profile==InputProfile::sparse_pin && (!elf || size<64))
        throw std::runtime_error("not a pinned plaintext sparse startup fixture");
    if(sce)throw std::runtime_error("SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started");
    if(profile==InputProfile::ppu_elf) {
        if(prefix_size<4)throw std::runtime_error("truncated executable format signature; guest not started");
        if(!elf)throw std::runtime_error("unrecognized executable signature; expected a plaintext ELF file; guest not started");
        if(size<64)throw std::runtime_error("incomplete or unsupported ELF64 header; guest not started");
    }
    if(profile==InputProfile::spu_elf && (!elf || size<52))
        throw std::runtime_error("spu-elf: expected plaintext ELF32 magic and complete header");
    // ELF magic is not validation. The complete bounded plaintext candidate
    // still goes through its existing loader/pin. The explicit raw SPU mode
    // admits raw words, not an SCE-family signature.
    std::vector<std::uint8_t> data(size);
    std::copy_n(prefix.begin(),prefix_size,data.begin());
    if(size>prefix_size && !in.read(reinterpret_cast<char*>(data.data()+prefix_size),static_cast<std::streamsize>(size-prefix_size)))
        throw std::runtime_error("incomplete input read");
    return data;
}

// Metadata-only SCE diagnostic. Never follows any offset, reads body data,
// interprets protection-related fields, or admits this input to a guest.
int preflight_sce_header(const char* name_arg) {
    const auto report=[](std::string_view status) {
        std::cout << "preflight.profile=sce-header stage=outer-header status=" << status
                  << " guest_started=0 retired=0\n";
    };
    const auto reject=[&](std::string_view reason) {
        report("rejected");std::cerr << reason << '\n';return 1;
    };
    try {
        const auto path=input_path(name_arg);
        std::error_code ec;
        if(!std::filesystem::is_regular_file(path,ec) || ec)return reject("cannot open regular input");
        std::ifstream in;
        // Request unbuffered I/O before open; read only the fixed outer
        // header, regardless of the file's length or contents beyond it.
        in.rdbuf()->pubsetbuf(nullptr,0);
        in.open(path,std::ios::binary|std::ios::ate);
        if(!in)return reject("cannot open regular input");
        const auto end=in.tellg();
        if(end<0)return reject("cannot determine input length");
        const auto size=static_cast<std::uint64_t>(end);
        if(size<4)return reject("truncated SCE signature");
        std::array<std::uint8_t,32> outer{};
        const auto n=static_cast<std::streamsize>(size<outer.size()?size:outer.size());
        in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(outer.data()),n))return reject("incomplete outer header read");
        if(outer[0]!='S' || outer[1]!='C' || outer[2]!='E' || outer[3]!=0)
            return reject("not an SCE-family signature");
        if(size<outer.size())return reject("truncated SCE outer header");
        const auto be=[&](std::size_t offset,unsigned width) {
            std::uint64_t value=0;
            for(unsigned i=0;i<width;++i)value=(value<<8)|outer[offset+i];
            return value;
        };
        // Only outer format version/type and the claimed header length
        // are inspected. No protection flags, body lengths or pointers.
        const auto version=be(4,4),type=be(10,2),header_bytes=be(16,8);
        const bool bounds=header_bytes>=outer.size() && header_bytes<=size;
        const bool recognized=version==2 && type==1;
        report(!recognized?"unsupported-layout":!bounds?"invalid-header-bounds":"outer-header-observed");
        std::cout << "sce.header_version=" << version << " type=" << type << " file_bytes=" << size
                  << " header_bounds=" << (bounds?"within-file":"invalid") << '\n';
        std::cerr << "SCE/SELF-family container remains unverified and unsupported for execution\n";
        return 1;
    } catch (const std::exception&) {
        return reject("cannot inspect regular input");
    }
}

// Image-only diagnostic. The same loader runs in a private bounded Memory;
// no CPU, process, PRX binding, stack, startup TLS, imports or work queue.
enum class CellImageProfile { compact, sparse, legacy_param, sparse_psl1ght_param };
int preflight_cell_elf(const char* path, CellImageProfile profile) {
    const bool sparse=profile==CellImageProfile::sparse || profile==CellImageProfile::sparse_psl1ght_param;
    const bool legacy_param=profile==CellImageProfile::legacy_param;
    const bool psl1ght_param=profile==CellImageProfile::sparse_psl1ght_param;
    const char* profile_name=legacy_param?"cell-legacy-param":psl1ght_param?"cell-sparse-psl1ght-param":sparse?"cell-sparse":"cell";
    const auto report = [&](const char* status) {
        std::cout << "preflight.profile=" << profile_name
                  << " stage=elf-image status=" << status
                  << " guest_started=0 retired=0\n";
    };
    try {
        const auto data=read_file(input_path(path), 64u*1024u*1024u,InputProfile::ppu_elf);
        Memory image(ppu_ram);
        const auto elf=load_elf(data,image,{.cell_thread=true,.cell_explicit_process_parameters=legacy_param,
                                          .cell_sparse_image=sparse,.cell_psl1ght_process_parameters=psl1ght_param});
        if(!elf) {
            report("rejected");
            std::cerr << elf.error << '\n';
            return 1;
        }
        if(!elf.tls) {
            report("rejected");
            std::cerr << "missing validated CELL_LV2 TLS template\n";
            return 1;
        }
        if((legacy_param || psl1ght_param) && !elf.process_parameters) {
            report("rejected");
            std::cerr << "missing validated CELL_LV2 process parameters\n";
            return 1;
        }
        report("validated-image-only");
        std::cout << "preflight.entry=0x" << std::hex << elf.entry
                  << " toc=0x" << elf.toc << " tls_va=0x" << elf.tls->va << std::dec
                  << " tls_filesz=" << elf.tls->filesz << " tls_memsz=" << elf.tls->memsz
                  << " sparse_image=" << image.has_sparse_image() << '\n';
        if(legacy_param || psl1ght_param){
            const auto& param=*elf.process_parameters;
            std::cout << "preflight.process.version=0x" << std::hex << param.version
                      << " sdk=0x" << param.sdk_version << std::dec
                      << " priority=" << param.primary_prio << " stack=" << param.primary_stacksize
                      << " malloc_page=" << param.malloc_pagesize << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        report("rejected");
        std::cerr << e.what() << '\n';
        return 1;
    }
}

// Image-only static SPU ELF diagnostic. A private bounded local store is
// populated by the existing loader; no SPU CPU, PC, registers or scheduler.
int preflight_spu_elf(const char* path, SpuElfNoteProfile profile) {
    const auto* profile_name=profile==SpuElfNoteProfile::legacy_fixed32?"spu-legacy-name":"spu";
    const auto report=[&](const char* status) {
        std::cout << "preflight.profile=" << profile_name << " stage=elf-image status="
                  << status << " guest_started=0 retired=0\n";
    };
    try {
        const auto data=read_file(input_path(path),4u*1024u*1024u,InputProfile::spu_elf);
        Memory image(Spu::local_size);
        const auto elf=load_spu_elf(data,image,profile);
        if(!elf) {
            report("rejected");
            std::cerr << "spu-elf: " << name(elf.status);
            if(elf.index)std::cerr << " (index " << *elf.index << ')';
            std::cerr << '\n';
            return 1;
        }
        report("validated-image-only");
        std::cout << "preflight.entry=0x" << std::hex << elf.entry << std::dec
                  << " file_bytes=" << data.size() << " local_store_bytes=" << image.size() << '\n';
        return 0;
    } catch (const std::exception& e) {
        report("rejected");
        std::cerr << e.what() << '\n';
        return 1;
    }
}

// Diagnostic execution only of two explicitly pinned plaintext fixtures.
// This is the existing 0.82 observer profile, not a generic sparse fallback.
int run_sparse_startup_082(const char* name_arg,std::uint64_t budget) {
    const auto reject=[](std::string_view why) {
        std::cout << "startup.profile=cell-sparse-082 status=rejected guest_started=0 retired=0\n";
        std::cerr << why << '\n';return 1;
    };
    const auto path=input_path(name_arg);
    std::vector<std::uint8_t> data;
    try {data=read_file(path,64u*1024u*1024u,InputProfile::sparse_pin);}
    catch(const std::exception& e){return reject(e.what());}
    // Same exact external content pin as test-public-psl1ght-mmapper-object,
    // plus one in-tree-generated startup regression. Nothing is decrypted.
    const auto digest=sha256_hex(data);
    constexpr std::string_view public_digest="a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4";
    constexpr std::string_view owned_digest="ebc2d307b5780872201208b2cb220e2e2e6cfaf362cf9d962cad556738813d62";
    if(digest!=public_digest && digest!=owned_digest)return reject("not a pinned plaintext sparse startup fixture");
    Memory memory(ppu_ram);Ppu p;
    const auto image=load_elf(data,memory,{.cell_thread=true,.cell_sparse_image=true});
    if(!image)return reject(image.error);
    Lv2Process process(image.tls);
    const auto basename=path.filename().u8string();
    const std::string filename(basename.begin(),basename.end());
    if(const auto error=prepare_sparse_startup_082(data,image,memory,process,p,filename);!error.empty())return reject(error);
    std::cout << "startup.profile=cell-sparse-082 fixture=" << (digest==public_digest ? "public-rsxtimestamp" : "owned-regression")
              << " status=running guest_started=1 budget=" << budget << '\n';
    std::uint64_t retired=0;Lv2Result r{};
    do {
        r=process.run(p,memory,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget || !r.cpu.retired)break;
    } while(retired<budget);
    r.cpu.retired=retired;print(r.cpu);
    std::cout << "startup.imports_bound=" << process.imports().count() << " calls=" << process.import_calls()
              << " tls_ready=" << process.tls_ready() << " gcm_context=" << bool(process.gcm_first_segment())
              << " accepted_publications=" << process.rsx_fifo_stats().publishes << '\n';
    if(r.cpu.reason==Stop::unhandled_syscall)std::cout << "lv2.unhandled_id=" << r.syscall << '\n';
    if(const auto* imp=process.imports().at_trap(r.cpu.pc);
        imp && r.cpu.opcode==0x44000002 && imp->nid==r.cpu.detail &&
        (r.cpu.reason==Stop::unhandled_import || r.cpu.reason==Stop::model_limit || r.cpu.reason==Stop::memory))
        std::cout << "startup.import_stop=" << imp->library << ":0x" << std::hex << imp->nid << std::dec << '\n';
    if(r.cpu.reason==Stop::guest_exit){std::cout << "lv2.exit_status=" << r.exit_status << '\n';return r.exit_status==0?0:1;}
    return 1;
}

int usage() {
    std::cerr << "usage: cellseed --demo-ppu | --demo-spu | --demo-dma | --demo-mfc | --cpu-bench [iterations]\n"
              << "       cellseed --lv2-ramfs FILE [budget] (opt-in RAM output, no host filesystem)\n"
              << "       cellseed --lv2-cell-page-ramfs-summary FILE [budget] (counts only, no hex dump)\n"
              << "       cellseed --lv2-tty-large | --lv2-cell-page-ramfs-tty-large-summary FILE [budget] (opt-in 16 MiB TTY, bounded preview)\n"
              << "       cellseed --lv2-cell-page-gcm-virtual-video | --lv2-cell-page-gcm-display-setup | --lv2-cell-page-gcm-sysutil-registry | --lv2-cell-page-gcm-sysutil-poll | --lv2-cell-page-gcm-flip-waiting | --lv2-cell-page-gcm-flip-append | --lv2-cell-page-gcm-raster-state | --lv2-cell-page-gcm-transform-state | --lv2-cell-page-gcm-shader-parameters | --lv2-cell-page-gcm-vertex-arrays | --lv2-cell-page-gcm-fragment-binding | --lv2-cell-page-gcm-surface-state | --lv2-cell-page-gcm-clear-state | --lv2-cell-page-gcm-primitive-state | --lv2-cell-page-gcm-point-bridge FILE [budget] (opt-in virtual display metadata; no rendering/IRQ)\n"
              << "       cellseed --lv2-cell-page-gcm-first-segment FILE [budget] (opt-in first GCM segment only; no rendering/IRQ)\n"
              << "       cellseed --lv2-rsx-mapped-fifo FILE [budget] (opt-in raw IO mapping and NOP/SET_REF; no graphics)\n"
              << "       cellseed --lv2-rsx-idle-context FILE [budget] (opt-in backed idle context; no GPU/interrupts)\n"
              << "       cellseed --lv2-event-flags | --lv2-cell-page-event-flags FILE [budget] (opt-in private flag state; no waits or scheduling)\n"
              << "       cellseed --lv2-event-flags-immediate | --lv2-cell-page-event-flags-immediate FILE [budget] (immediate wait/trywait only)\n"
              << "       cellseed --lv2-event-flags-timed | --lv2-cell-page-event-flags-timed FILE [budget] (isolated finite virtual timeout)\n"
              << "       cellseed --lv2-event-flags-cancel | --lv2-cell-page-event-flags-cancel FILE [budget] (private cancel, zero queued waiters only)\n"
              << "       cellseed --lv2-rsx-resources FILE [budget] (opt-in device/VRAM only; no GCM context)\n"
              << "       cellseed --gcm-user-fifo FILE [budget] (isolated custom homebrew fixture)\n"
              << "       cellseed --demo-sched [quantum]\n"
              << "       cellseed --elf FILE [budget] | --elf-v1 FILE [budget] | --spu FILE [budget]\n"
              << "       cellseed --elf-preflight-cell FILE | --elf-preflight-cell-sparse FILE (validate image only; no guest execution)\n"
              << "       cellseed --elf-preflight-spu FILE | --elf-preflight-spu-legacy-name FILE (validate image only; no guest execution)\n"
              << "       cellseed --elf-preflight-cell-legacy-param FILE | --elf-preflight-cell-sparse-psl1ght-param FILE (explicit process record; validate image only; no guest execution)\n"
              << "       cellseed --sce-header-preflight FILE (outer metadata only; execution unsupported)\n"
              << "       cellseed --lv2-cell-sparse-startup-082 FILE [budget] (pinned plaintext diagnostic only; max 100000)\n"
              << "       cellseed --lv2-cell-page-thread-multi-mutex FILE [budget] (opt-in ordered multiple lightweight mutex waiters)\n"
              << "       cellseed --lv2-cell-page-thread-joinable-wave FILE [budget] (opt-in final joinable guest worker)\n"
              << "       cellseed --lv2-cell-page-thread-detached-quartet FILE [budget] (opt-in four concurrent detached slots)\n"
              << "       cellseed --lv2-cell-page-thread-detached-trio FILE [budget] (opt-in three concurrent detached slots)\n"
              << "       cellseed --lv2-cell-page-thread-detached-pair FILE [budget] (opt-in two concurrent detached slots)\n"
              << "       cellseed --lv2-cell-page-thread-detached-reuse FILE [budget] (opt-in one detached slot after master join)\n"
              << "       cellseed --lv2-cell-page-thread-fifth-sibling-zombies FILE [budget] (opt-in exited-child zombie lifetime)\n"
              << "       cellseed --lv2-cell-page-thread-fifth-sibling-exit FILE [budget] (opt-in callback-free guest thread exit wrapper)\n"
              << "       cellseed --lv2-cell-page-thread-fifth-sibling-sync FILE [budget] (opt-in main, master and five nested siblings)\n"
              << "       cellseed --lv2-cell-page-thread-fourth-sibling-sync FILE [budget] (opt-in main, master and four nested siblings)\n"
              << "       cellseed --lv2-cell-page-thread-third-sibling-sync FILE [budget] (opt-in main, master and three nested siblings)\n"
              << "       cellseed --lv2-cell-page-thread-sibling-sync FILE [budget] (opt-in main, master and two nested siblings)\n"
              << "       cellseed --lv2-cell-page-thread-nested-sync FILE [budget] (opt-in main, worker and one nested child)\n"
              << "       cellseed --lv2-cell-page-thread-pair-sync FILE [budget] (opt-in two-context event flags and lwmutex)\n"
              << "       cellseed --lv2-cell-page-thread-pair-event-flags FILE [budget] (opt-in two private PPU event waiters; bounded virtual deadlines)\n"
              << "       cellseed --lv2-cell-page-thread-pair FILE [budget] (opt-in one joinable worker, bounded TLS; no event/device queues)\n"
              << "       cellseed --lv2-cell-thread FILE [budget] | --lv2-cell-page[-ramfs] FILE [budget] | --lv2-imports[-v1] FILE [budget] | --lv2 FILE [budget] | --lv2-v1 FILE [budget] | --spu-elf FILE [budget] | --spu-elf-legacy-name FILE [budget]\n";
    return 2;
}

int demo_ppu(bool benchmark, std::uint64_t iterations) {
    Memory mem(1024);
    Ppu ppu;
    ppu.gpr[5] = iterations;
    constexpr std::array code{
        0x38600000u, // li r3, 0
        0x38800001u, // li r4, 1
        0x7ca903a6u, // mtctr r5
        0x7c632214u, // add r3, r3, r4
        0x38840001u, // addi r4, r4, 1
        0x4200fff8u, // bdnz -8
        0x44000002u  // sc (synthetic harness stop)
    };
    for (unsigned i = 0; i != code.size(); ++i) mem.write(4 * i, 4, code[i]);
    const auto begin = clock_type::now();
    const auto r = ppu.run(mem, 3 * iterations + 4);
    const auto seconds = std::chrono::duration<double>(clock_type::now() - begin).count();
    print(r);
    std::cout << "ppu.r3=" << ppu.gpr[3] << '\n';
    if (benchmark && seconds > 0) {
        std::cout << std::fixed << std::setprecision(3) << "seconds=" << seconds
                  << " ppu_mips=" << static_cast<double>(r.retired) / seconds / 1e6 << " (synthetic CPU loop, not FPS)\n";
    }
    return r.reason == Stop::syscall && ppu.gpr[3] == iterations * (iterations + 1) / 2 ? 0 : 1;
}

int demo_spu() {
    Spu spu;
    constexpr std::array code{
        0x40800381u, // il $1,7
        0x1c014082u, // ai $2,$1,5
        0x42008003u, // ila $3,0x100
        0x24000182u, // stqd $2,0($3)
        0x34000184u, // lqd $4,0($3)
        0x00002123u  // stop 0x2123
    };
    for (unsigned i = 0; i != code.size(); ++i) spu.local.write(4 * i, 4, code[i]);
    const auto r = spu.run(default_budget);
    print(r);
    std::cout << "spu.r4=" << spu.gpr[4][0] << ',' << spu.gpr[4][1] << ',' << spu.gpr[4][2] << ',' << spu.gpr[4][3] << '\n';
    return r.reason == Stop::signal && r.detail == 0x2123 && spu.gpr[4] == Spu::Quad{12, 12, 12, 12} ? 0 : 1;
}

int demo_dma(bool guest_channels) {
    Memory ram(0x200);
    Ppu ppu;
    Spu spu;
    constexpr std::array produce{
        0x38600001u, 0x90600100u, // li r3,1; stw r3,0x100(0)
        0x38600002u, 0x90600104u,
        0x38600003u, 0x90600108u,
        0x38600004u, 0x9060010cu,
        0x44000002u, // raw CPU stop (not an LV2 call in this demo)
    };
    constexpr std::array process{
        0x42008003u, // ila $3,0x100
        0x34000182u, // lqd $2,0($3)
        0x1c028102u, // ai $2,$2,10
        0x24004182u, // stqd $2,16($3)
        0x00000077u, // stop 0x77
    };
    constexpr auto wr = [](unsigned ca, unsigned rt) { return 0x21a00000u | (ca << 7) | rt; };
    constexpr auto rd = [](unsigned ca, unsigned rt) { return 0x01a00000u | (ca << 7) | rt; };
    constexpr auto il = [](unsigned rt, unsigned imm) { return 0x40800000u | (imm << 7) | rt; };
    constexpr auto ilhu = [](unsigned rt, unsigned imm) { return 0x41000000u | (imm << 7) | rt; };
    constexpr std::array channel_program{
        il(3, 0x100), wr(16, 3), wr(18, 3),              // LSA and EA low; EAH defaults to 0
        il(4, 16), wr(19, 4), il(5, 2), wr(20, 5),      // size 16, tag 2
        il(6, 0x40), wr(21, 6),                          // GET
        il(7, 4), wr(22, 7), wr(23, 5), rd(24, 8),      // wait-all for tag 2
        0x34000182u, 0x1c028102u, 0x24004182u,           // lqd; ai +10; stqd
        il(9, 0x110), wr(16, 9), il(10, 0x120), wr(18, 10),
        wr(19, 4), il(11, 31), wr(20, 11), il(12, 0x20), wr(21, 12), // PUT, tag 31
        ilhu(13, 0x8000), wr(22, 13), wr(23, 5), rd(24, 15), // bit 31
        0x00000077u,
    };
    constexpr std::array consume{
        0x80600120u, 0x80800124u, 0x7c632214u, // lwz r3; lwz r4; add r3,r3,r4
        0x80800128u, 0x7c632214u,
        0x8080012cu, 0x7c632214u,
        0x44000002u,
    };
    for (unsigned i = 0; i != produce.size(); ++i) ram.write(4 * i, 4, produce[i]);
    if (guest_channels) {
        for (unsigned i = 0; i != channel_program.size(); ++i) spu.local.write(4 * i, 4, channel_program[i]);
    } else {
        for (unsigned i = 0; i != process.size(); ++i) spu.local.write(4 * i, 4, process[i]);
    }
    for (unsigned i = 0; i != consume.size(); ++i) ram.write(0x40 + 4 * i, 4, consume[i]);
    const auto produced = ppu.run(ram, default_budget);
    if (produced.reason != Stop::syscall) { print(produced); return 1; }
    if (guest_channels) {
        MfcChannels channels(ram, spu);
        const auto worked = channels.run(default_budget);
        if (worked.reason != Stop::signal || worked.detail != 0x77) {
            print(worked);
            if (const auto& fault = channels.fault()) {
                std::cerr << "mfc.fault=" << name(fault->kind) << " channel=" << fault->channel
                          << " value=0x" << std::hex << fault->value << std::dec;
                if (fault->kind == MfcFault::dma_error) std::cerr << " dma=" << name(fault->dma_status);
                std::cerr << '\n';
            }
            return 1;
        }
        const auto counts = channels.counters();
        if (counts.gets != 1 || counts.puts != 1 || spu.gpr[8] != Spu::Quad{4, 0, 0, 0} ||
            spu.gpr[15] != Spu::Quad{0x8000'0000u, 0, 0, 0}) return 1;
        std::cout << "mfc.get.commands=" << counts.gets << " mfc.put.commands=" << counts.puts
                  << " mfc.tag.status=0x" << std::hex << spu.gpr[8][0] << ",0x" << spu.gpr[15][0]
                  << std::dec << '\n';
    } else {
        const auto get = mfc_transfer(ram, spu, {DmaDirection::get, 0x100, 0x100, 16});
        if (!get) { std::cerr << "dma.get=" << name(get.status) << '\n'; return 1; }
        const auto worked = spu.run(default_budget);
        if (worked.reason != Stop::signal || worked.detail != 0x77) { print(worked); return 1; }
        const auto put = mfc_transfer(ram, spu, {DmaDirection::put, 0x120, 0x110, 16});
        if (!put) { std::cerr << "dma.put=" << name(put.status) << '\n'; return 1; }
        std::cout << "dma.get.bytes=" << get.transferred << " dma.put.bytes=" << put.transferred << '\n';
    }
    ppu.pc = 0x40;
    const auto finished = ppu.run(ram, default_budget);
    if (finished.reason != Stop::syscall) { print(finished); return 1; }
    std::cout << "ppu.r3=" << ppu.gpr[3] << '\n';
    for (unsigned i = 0; i < 4; ++i) {
        if (ram.read(0x100 + 4 * i, 4) != 1 + i || ram.read(0x120 + 4 * i, 4) != 11 + i) return 1;
    }
    return ppu.gpr[3] == 50 ? 0 : 1;
}
}

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    using namespace cellseed;
    const auto command = std::string_view(argv[1]);
    try {
        if (argc == 2 && command == "--demo-ppu") return demo_ppu(false, 10);
        if (argc == 2 && command == "--demo-spu") return demo_spu();
        if (argc == 2 && command == "--demo-dma") return demo_dma(false);
        if (argc == 2 && command == "--demo-mfc") return demo_dma(true);
        if (command == "--demo-sched" && argc <= 3) {
            std::uint64_t quantum = 3;
            if ((argc == 3 && !parse(argv[2], quantum)) || quantum > 1024) return usage();
            return demo_scheduler(quantum, std::cout, std::cerr);
        }
        if (command == "--cpu-bench" && argc <= 3) {
            std::uint64_t iterations = 5'000'000;
            if ((argc == 3 && !parse(argv[2], iterations)) || iterations > 1'000'000'000) return usage();
            return demo_ppu(true, iterations);
        }
        if(command=="--sce-header-preflight") {
            if(argc!=3)return usage();
            return preflight_sce_header(argv[2]);
        }
        if (command=="--elf-preflight-cell" || command=="--elf-preflight-cell-sparse" ||
            command=="--elf-preflight-cell-legacy-param" || command=="--elf-preflight-cell-sparse-psl1ght-param") {
            if(argc!=3) return usage();
            const auto profile=command=="--elf-preflight-cell-legacy-param"?CellImageProfile::legacy_param:
                command=="--elf-preflight-cell-sparse-psl1ght-param"?CellImageProfile::sparse_psl1ght_param:
                command=="--elf-preflight-cell-sparse"?CellImageProfile::sparse:CellImageProfile::compact;
            return preflight_cell_elf(argv[2],profile);
        }
        if (argc < 3 || argc > 4) return usage();
        if(command=="--elf-preflight-spu" || command=="--elf-preflight-spu-legacy-name") {
            if(argc!=3)return usage();
            return preflight_spu_elf(argv[2], command=="--elf-preflight-spu-legacy-name"
                ? SpuElfNoteProfile::legacy_fixed32 : SpuElfNoteProfile::strict);
        }
        if(command=="--lv2-cell-sparse-startup-082") {
            std::uint64_t limit=100000;
            if((argc==4 && !parse(argv[3],limit)) || limit>100000)return usage();
            return run_sparse_startup_082(argv[2],limit);
        }
        auto budget = default_budget;
        if (argc == 4 && !parse(argv[3], budget)) return usage();
        if (command=="--gcm-user-fifo") {
            if(budget>5'000'000) return usage();
            return run_gcm_user_fixture(read_file(input_path(argv[2]),64u<<20,InputProfile::ppu_elf),budget,std::cout,std::cerr);
        }
        const bool large_tty_summary=command=="--lv2-cell-page-ramfs-tty-large-summary";
        const bool large_tty=large_tty_summary || command=="--lv2-tty-large";
        const bool summary=large_tty_summary || command=="--lv2-cell-page-ramfs-summary";
        const bool page_ramfs=command=="--lv2-cell-page-ramfs" || summary;
        const bool rsx_point_bridge=command=="--lv2-cell-page-gcm-point-bridge";
        const bool rsx_primitive_state=rsx_point_bridge || command=="--lv2-cell-page-gcm-primitive-state";
        const bool rsx_clear_state=rsx_primitive_state || command=="--lv2-cell-page-gcm-clear-state";
        const bool rsx_surface_state=rsx_clear_state || command=="--lv2-cell-page-gcm-surface-state";
        const bool rsx_fragment_binding=rsx_surface_state || command=="--lv2-cell-page-gcm-fragment-binding";
        const bool rsx_vertex_arrays=rsx_fragment_binding || command=="--lv2-cell-page-gcm-vertex-arrays";
        const bool rsx_shader_parameters=rsx_vertex_arrays || command=="--lv2-cell-page-gcm-shader-parameters";
        const bool rsx_transform_state=rsx_shader_parameters || command=="--lv2-cell-page-gcm-transform-state";
        const bool rsx_raster_state=rsx_transform_state || command=="--lv2-cell-page-gcm-raster-state";
        const bool flip_append=rsx_raster_state || command=="--lv2-cell-page-gcm-flip-append";
        const bool flip_waiting=flip_append || command=="--lv2-cell-page-gcm-flip-waiting";
        const bool sysutil_pending=flip_waiting || command=="--lv2-cell-page-gcm-sysutil-poll";
        const bool sysutil_registry=sysutil_pending || command=="--lv2-cell-page-gcm-sysutil-registry";
        const bool display_setup=sysutil_registry || command=="--lv2-cell-page-gcm-display-setup";
        const bool virtual_video=display_setup || command=="--lv2-cell-page-gcm-virtual-video";
        const bool gcm_first_segment=virtual_video || command=="--lv2-cell-page-gcm-first-segment";
        const bool cancel_flags=command=="--lv2-event-flags-cancel" || command=="--lv2-cell-page-event-flags-cancel";
        const bool timed_flags=cancel_flags || command=="--lv2-cell-page-event-flags-timed" || command=="--lv2-event-flags-timed";
        const bool immediate_flags=timed_flags || command=="--lv2-cell-page-event-flags-immediate" || command=="--lv2-event-flags-immediate";
        const bool page_event_flags=command=="--lv2-cell-page-event-flags" || command=="--lv2-cell-page-event-flags-immediate" || command=="--lv2-cell-page-event-flags-timed" || command=="--lv2-cell-page-event-flags-cancel";
        const bool event_flags=page_event_flags || immediate_flags || command=="--lv2-event-flags";
        const bool semaphore_poster_overflow=command=="--lv2-cell-page-thread-semaphore-poster-overflow";
        const bool semaphore_detached_final=semaphore_poster_overflow || command=="--lv2-cell-page-thread-semaphore-detached-final";
        const bool semaphore_poster_second=semaphore_detached_final || command=="--lv2-cell-page-thread-semaphore-poster-second";
        const bool semaphore_poster=semaphore_poster_second || command=="--lv2-cell-page-thread-semaphore-poster-joinable";
        const bool semaphore_detached_trio=semaphore_poster || command=="--lv2-cell-page-thread-semaphore-detached-trio";
        const bool semaphore_detached_pair=semaphore_detached_trio || command=="--lv2-cell-page-thread-semaphore-detached-pair";
        const bool semaphore_detached=semaphore_detached_pair || command=="--lv2-cell-page-thread-semaphore-detached";
        const bool semaphore_reuse=semaphore_detached || command=="--lv2-cell-page-thread-semaphore-reuse";
        const bool semaphores=semaphore_reuse || command=="--lv2-cell-page-thread-semaphores";
        const bool multi_mutex=semaphores || command=="--lv2-cell-page-thread-multi-mutex";
        const bool joinable_wave=multi_mutex || command=="--lv2-cell-page-thread-joinable-wave";
        const bool detached_quartet=joinable_wave || command=="--lv2-cell-page-thread-detached-quartet";
        const bool detached_trio=detached_quartet || command=="--lv2-cell-page-thread-detached-trio";
        const bool detached_pair=detached_trio || command=="--lv2-cell-page-thread-detached-pair";
        const bool detached_reuse=detached_pair || command=="--lv2-cell-page-thread-detached-reuse";
        const bool zombie_master_exit=detached_reuse || command=="--lv2-cell-page-thread-fifth-sibling-zombies";
        const bool exit_wrapper=zombie_master_exit || command=="--lv2-cell-page-thread-fifth-sibling-exit";
        const bool fifth_sibling_sync=exit_wrapper || command=="--lv2-cell-page-thread-fifth-sibling-sync";
        const bool fourth_sibling_sync=fifth_sibling_sync || command=="--lv2-cell-page-thread-fourth-sibling-sync";
        const bool third_sibling_sync=fourth_sibling_sync || command=="--lv2-cell-page-thread-third-sibling-sync";
        const bool sibling_sync=third_sibling_sync || command=="--lv2-cell-page-thread-sibling-sync";
        const bool nested_sync=sibling_sync || command=="--lv2-cell-page-thread-nested-sync";
        const bool pair_sync=nested_sync || command=="--lv2-cell-page-thread-pair-sync";
        const bool pair_events=pair_sync || command=="--lv2-cell-page-thread-pair-event-flags";
        const bool thread_pair=pair_events || command=="--lv2-cell-page-thread-pair";
        const bool default_page=thread_pair || gcm_first_segment || page_event_flags || command=="--lv2-cell-page" || page_ramfs;
        const bool ramfs=command=="--lv2-ramfs" || page_ramfs;
        const bool cell_thread=default_page || command=="--lv2-cell-thread";
        const bool imported=cell_thread || command=="--lv2-imports" || command=="--lv2-imports-v1";
        const bool rsx_resources=command=="--lv2-rsx-resources";
        const bool rsx_idle_context=command=="--lv2-rsx-idle-context";
        const bool rsx_mapped_fifo=command=="--lv2-rsx-mapped-fifo";
        const bool lv2 = event_flags || large_tty || rsx_mapped_fifo || rsx_idle_context || rsx_resources || ramfs || imported || command == "--lv2" || command == "--lv2-v1";
        if (command == "--elf" || command == "--elf-v1" || lv2) {
            const auto path = input_path(argv[2]);
            const auto data = read_file(path, 64 * 1024 * 1024,InputProfile::ppu_elf);
            Memory mem(ppu_ram);
            Ppu ppu;
            const auto elf = load_elf(data, mem, {.elf_v1_descriptor = command == "--elf-v1" || command == "--lv2-v1" || command=="--lv2-imports-v1", .cell_thread=cell_thread});
            if (!elf) {
                std::cerr << elf.error << '\n';
                return 1;
            }
            ppu.pc = elf.entry;
            ppu.gpr[2] = elf.toc;
            ppu.gpr[11] = elf.environment;
            if (lv2) {
                Lv2Process process(elf.tls);
                if(thread_pair && !(semaphore_poster_overflow?process.enable_thread_semaphore_poster_overflow():semaphore_detached_final?process.enable_thread_semaphore_detached_final():semaphore_poster_second?process.enable_thread_semaphore_poster_second():semaphore_poster?process.enable_thread_semaphore_poster_joinable():semaphore_detached_trio?process.enable_thread_semaphore_detached_trio():semaphore_detached_pair?process.enable_thread_semaphore_detached_pair():semaphore_detached?process.enable_thread_semaphore_detached():semaphore_reuse?process.enable_thread_semaphore_reuse():semaphores?process.enable_thread_semaphores():multi_mutex?process.enable_thread_multi_mutex():joinable_wave?process.enable_thread_joinable_wave():detached_quartet?process.enable_thread_detached_quartet():detached_trio?process.enable_thread_detached_trio():detached_pair?process.enable_thread_detached_pair():detached_reuse?process.enable_thread_detached_reuse():zombie_master_exit?process.enable_thread_fifth_sibling_zombies():exit_wrapper?process.enable_thread_fifth_sibling_exit():fifth_sibling_sync?process.enable_thread_fifth_sibling_sync():fourth_sibling_sync?process.enable_thread_fourth_sibling_sync():third_sibling_sync?process.enable_thread_third_sibling_sync():sibling_sync?process.enable_thread_sibling_sync():nested_sync?process.enable_thread_nested_sync():pair_sync?process.enable_thread_pair_sync():pair_events?process.enable_thread_pair_events():process.enable_thread_pair())){std::cerr<<"unsupported bounded thread-pair TLS profile\n";return 1;}
                if(event_flags && !process.enable_event_flags(immediate_flags,timed_flags,cancel_flags))throw std::logic_error("event flag profile unavailable");
                if(large_tty && !process.enable_large_tty()) throw std::logic_error("large TTY profile unavailable");
                if(rsx_point_bridge && !process.enable_rsx_point_bridge()) throw std::logic_error("RSX point bridge profile unavailable");
                if(rsx_primitive_state && !rsx_point_bridge && !process.enable_rsx_primitive_state()) throw std::logic_error("RSX primitive state profile unavailable");
                if(rsx_clear_state && !rsx_primitive_state && !process.enable_rsx_clear_state()) throw std::logic_error("RSX clear state profile unavailable");
                if(rsx_surface_state && !rsx_clear_state && !process.enable_rsx_surface_state()) throw std::logic_error("RSX surface state profile unavailable");
                if(rsx_fragment_binding && !rsx_surface_state && !process.enable_rsx_fragment_binding()) throw std::logic_error("RSX fragment binding profile unavailable");
                if(rsx_vertex_arrays && !rsx_fragment_binding && !process.enable_rsx_vertex_arrays()) throw std::logic_error("RSX vertex arrays profile unavailable");
                if(rsx_shader_parameters && !rsx_vertex_arrays && !process.enable_rsx_shader_parameters()) throw std::logic_error("RSX shader parameters profile unavailable");
                if(rsx_transform_state && !rsx_shader_parameters && !process.enable_rsx_transform_state()) throw std::logic_error("RSX transform state profile unavailable");
                if(rsx_raster_state && !rsx_transform_state && !process.enable_rsx_raster_state()) throw std::logic_error("RSX raster state profile unavailable");
                if(flip_append && !rsx_raster_state && !process.enable_flip_append()) throw std::logic_error("flip append profile unavailable");
                if(flip_waiting && !flip_append && !process.enable_flip_waiting()) throw std::logic_error("flip waiting profile unavailable");
                if(sysutil_pending && !flip_waiting && !process.enable_sysutil_pending_queue()) throw std::logic_error("sysutil pending profile unavailable");
                if(sysutil_registry && !sysutil_pending && !process.enable_sysutil_registry()) throw std::logic_error("sysutil registry profile unavailable");
                if(display_setup && !sysutil_registry && !process.enable_display_setup()) throw std::logic_error("display setup profile unavailable");
                if(virtual_video && !display_setup && !process.enable_virtual_video()) throw std::logic_error("virtual video profile unavailable");
                if(gcm_first_segment && !virtual_video && !process.enable_gcm_first_segment()) throw std::logic_error("GCM first-segment profile unavailable");
                if(rsx_mapped_fifo && !process.enable_rsx_mapped_fifo()) throw std::logic_error("RSX mapped FIFO profile unavailable");
                if(rsx_idle_context && !process.enable_rsx_idle_context()) throw std::logic_error("RSX idle context profile unavailable");
                if(rsx_resources && !process.enable_rsx_resources()) throw std::logic_error("RSX resource profile unavailable");
                if(ramfs && !process.enable_ram_output()) throw std::logic_error("RAM output profile unavailable");
                if (elf.tls) {
                    ppu.gpr[7]=CellTls::thread; ppu.gpr[8]=elf.tls->va;
                    ppu.gpr[9]=elf.tls->filesz; ppu.gpr[10]=elf.tls->memsz;
                }
                if (imported) {
                    const auto error=process.imports().bind(data,mem,cell_thread);
                    if(!error.empty()) { std::cerr << "imports: " << error << '\n'; return 1; }
                    if(cell_thread) {
                        if(!mem.map_main_stack()) {std::cerr<<"cannot map main PPU stack\n";return 1;}
                        ppu.gpr[1]=Memory::initial_sp;
                        // Compact profile accepts only absent/empty process parameters: default libc page size.
                        if(default_page) ppu.gpr[12]=0x100000;
                        // The guest gets a real argv[0], but no host directory, host
                        // process options (including budget) or inherited environment.
                        const auto basename=path.filename().u8string();
                        const std::string filename(basename.begin(),basename.end());
                        const std::array<std::string_view,1> guest_args{filename};
                        if(filename.empty() || !install_entry_arguments(ppu,mem,guest_args,{})) {
                            std::cerr<<"cannot install compact process arguments\n";return 1;
                        }
                    }
                    std::cout << "prx.imports=" << process.imports().count()
                              << " supported=" << (thread_pair?process.imports().thread_pair_known_count(pair_sync,exit_wrapper):process.imports().known_count(cell_thread,gcm_first_segment,virtual_video,display_setup,sysutil_registry,sysutil_pending,flip_waiting,flip_append)) << '\n';
                }
                auto r = process.run(ppu, mem, budget);
                auto total = r.cpu.retired;
                // Single-thread fixture driver: fast-forward ONLY on an actual
                // sleep. Never busy-wait, never refresh the instruction budget.
                while (r.cpu.reason == Stop::timer_wait && total < budget) {
                    const auto wake = process.wake_us();
                    if (!wake || !process.advance_to(*wake)) {
                        throw std::logic_error("invalid virtual clock transition");
                    }
                    r = process.run(ppu, mem, budget - total);
                    total += r.cpu.retired;
                }
                r.cpu.retired = total;
                print(r.cpu);
                if(const auto* st=process.thread_pair_stats()) {
                    std::cout<<"lv2.thread_pair main="<<st->main_retired<<" worker="<<st->worker_retired
                             <<" creates="<<st->creates<<" joins="<<st->joins<<" blocked_joins="<<st->blocked_joins
                             <<" exits="<<st->exits<<" identities="<<st->identities
                             <<" worker_live="<<process.thread_pair_worker_live()
                             <<" main_waiting="<<process.thread_pair_main_waiting()<<'\n';
                }
                if(process.thread_pair_nested_enabled()){
                    const auto* st=process.thread_pair_stats();
                    std::cout<<"lv2.nested retired="<<st->nested_retired<<" nested_live="<<process.thread_pair_nested_live()
                             <<" worker_waiting="<<process.thread_pair_worker_waiting()<<" last_context="<<st->last_context<<'\n';
                }
                if(process.thread_pair_sibling_enabled()){
                    const auto* st=process.thread_pair_stats();
                    std::cout<<"lv2.sibling retired="<<st->sibling_retired<<" sibling_live="<<process.thread_pair_sibling_live()<<'\n';
                    if(const auto* accepted=process.last_pair_accepted_create())
                        std::cout<<"lv2.accepted_create caller=0x"<<std::hex<<accepted->caller<<" arg=0x"<<accepted->argument<<std::dec
                                 <<" priority="<<accepted->priority<<" stack="<<accepted->stack_bytes<<" flags="<<accepted->flags<<'\n';
                    if(const auto* req=process.last_pair_create_probe())
                        std::cout<<"lv2.create_request caller=0x"<<std::hex<<req->caller<<" arg=0x"<<req->argument<<std::dec
                                 <<" priority="<<req->priority<<" stack="<<req->stack_bytes<<" flags="<<req->flags<<'\n';
                }
                if(process.thread_pair_third_sibling_enabled()){
                    const auto* st=process.thread_pair_stats();
                    std::cout<<"lv2.third_sibling retired="<<st->third_sibling_retired<<" third_sibling_live="<<process.thread_pair_third_sibling_live()<<'\n';
                }
                if(process.thread_pair_fourth_sibling_enabled()){
                    const auto* st=process.thread_pair_stats();
                    std::cout<<"lv2.fourth_sibling retired="<<st->fourth_sibling_retired<<" fourth_sibling_live="<<process.thread_pair_fourth_sibling_live()<<'\n';
                }
                if(process.thread_pair_fifth_sibling_enabled()){
                    const auto* st=process.thread_pair_stats();
                    std::cout<<"lv2.fifth_sibling retired="<<st->fifth_sibling_retired<<" fifth_sibling_live="<<process.thread_pair_fifth_sibling_live()<<'\n';
                }
                if(const auto* st=process.thread_pair_wave_stats()){
                    std::cout<<"lv2.joinable_wave creates="<<st->creates<<" joined="<<st->joined<<" retired="<<st->retired
                             <<" live="<<process.thread_pair_wave_live()<<" id=0x"<<std::hex<<st->id
                             <<" exit_value=0x"<<st->exit_value<<std::dec<<" slot="<<st->slot
                             <<" tail_retired="<<process.thread_pair_stats()->wave_tail_retired<<'\n';
                }
                if(process.thread_pair_detached_quartet_enabled()){
                    std::cout<<"lv2.detached_quartet active="<<process.thread_pair_detached_count()
                             <<" fourth_live="<<process.thread_pair_detached_fourth_live()
                             <<" fourth_retired="<<process.thread_pair_stats()->detached_fourth_retired<<'\n';
                }
                if(process.thread_pair_detached_trio_enabled()){
                    std::cout<<"lv2.detached_trio active="<<process.thread_pair_detached_count()
                             <<" third_live="<<process.thread_pair_detached_third_live()
                             <<" third_retired="<<process.thread_pair_stats()->detached_third_retired<<'\n';
                }
                if(process.thread_pair_detached_pair_enabled()){
                    const auto* st=process.thread_pair_reuse_stats();
                    std::cout<<"lv2.detached_pair active="<<process.thread_pair_detached_count()
                             <<" second_live="<<process.thread_pair_detached_second_live()
                             <<" second_retired="<<process.thread_pair_stats()->detached_second_retired
                             <<" last_slot="<<st->last_slot<<" last_reaped_slot="<<st->last_reaped_slot<<'\n';
                }
                if(const auto* st=process.thread_pair_reuse_stats()){
                    std::cout<<"lv2.detached creates="<<st->creates<<" reaped="<<st->reaped<<" retired="<<st->retired
                             <<" live="<<process.thread_pair_detached_live()<<" last_id=0x"<<std::hex<<st->last_id
                             <<" last_reaped_id=0x"<<st->last_reaped_id<<std::dec<<'\n';
                }
                if(const auto* st=process.thread_pair_zombie_stats()){
                    std::cout<<"lv2.zombies master_exits="<<st->master_exits<<" pending="<<process.thread_pair_orphan_zombies()
                             <<" orphan_joins="<<st->orphan_joins<<" process_reaps="<<st->process_reaps<<'\n';
                }
                if(const auto* st=process.thread_pair_exit_stats()){
                    std::cout<<"lv2.thread_exit attempts="<<st->attempts<<" completed="<<st->completed
                             <<" caller=0x"<<std::hex<<st->last_caller<<" value=0x"<<st->last_value
                             <<" tls_tp=0x"<<st->last_tp<<std::dec<<'\n';
                }
                if(const auto* st=process.thread_pair_sleep_stats()){
                    std::cout<<"lv2.sleep enqueued="<<st->enqueued<<" completed="<<st->completed<<" immediate="<<st->immediate
                             <<" pending="<<process.thread_pair_sleep_waiters()<<" last_caller=0x"<<std::hex<<st->last_caller
                             <<std::dec<<" seconds="<<st->last_seconds<<" deadline_us="<<st->last_deadline<<'\n';
                }
                if(const auto* st=process.sequential_join_stats()){
                    std::cout<<"lv2.sequential_join creates="<<st->creates<<" joined="<<st->joined<<" retired="<<st->retired
                             <<" live="<<process.sequential_join_live()<<" id=0x"<<std::hex<<st->id<<" value=0x"<<st->exit_value<<std::dec<<'\n';
                }
                if(const auto* st=process.semaphore_stats()){
                    std::cout<<"lv2.semaphores creates="<<st->creates<<" destroys="<<st->destroys<<" gets="<<st->gets
                             <<" acquired="<<st->acquired<<" try_busy="<<st->try_busy<<" posts="<<st->posts<<" enqueued="<<st->enqueued
                             <<" woken="<<st->woken<<" timeouts="<<st->timeouts<<" deadlocks="<<st->deadlocks<<" reaped="<<st->reaped
                             <<" peak_waiters="<<st->peak_waiters<<" pending="<<process.semaphore_waiters()<<" live="<<process.semaphores().size()<<'\n';
                }
                if(const auto* st=process.thread_pair_multi_mutex_stats()){
                    std::cout<<"lv2.multi_mutex peak_waiters="<<st->peak_waiters<<" partial_transfers="<<st->partial_transfers
                             <<" last_owner=0x"<<std::hex<<st->last_owner<<" last_woken=0x"<<st->last_woken
                             <<std::dec<<" last_remaining="<<st->last_remaining<<'\n';
                }
                if(const auto* st=process.thread_pair_mutex_stats()){
                    std::cout<<"lv2.pair_mutex creates="<<st->creates<<" locks="<<st->locks<<" unlocks="<<st->unlocks
                             <<" destroys="<<st->destroys<<" waiters="<<process.thread_pair_mutex_waiters()
                             <<" enqueued="<<st->enqueued<<" transfers="<<st->transfers<<" timeouts="<<st->timeouts
                             <<" deadlocks="<<st->deadlocks<<" owner_errors="<<st->owner_errors<<" reaped="<<st->reaped
                             <<" live="<<process.lwmutex_queues().size()<<'\n';
                }
                if(const auto* st=process.thread_pair_flag_stats()){
                    const auto& e=process.event_flag_stats();
                    std::cout<<"lv2.pair_flags creates="<<e.creates<<" destroys="<<e.destroys<<" reaped="<<e.reaped
                             <<" sets="<<e.sets<<" cancels="<<e.cancels<<" waiters="<<process.thread_pair_flag_waiters()
                             <<" enqueued="<<st->enqueued<<" set_woken="<<st->set_woken<<" cancel_woken="<<st->cancel_woken
                             <<" timeouts="<<st->timeouts<<" deadlocks="<<st->deadlocks<<" live="<<process.event_flags().size()<<'\n';
                }
                if(rsx_mapped_fifo || gcm_first_segment) {
                    const auto& s=process.rsx_fifo_stats();
                    std::cout<<"rsx.mapped_fifo maps="<<s.maps<<" unmaps="<<s.unmaps<<" resets="<<s.resets
                             <<" publishes="<<s.publishes<<" nops="<<s.nops<<" set_ref_packets="<<s.set_refs<<'\n';
                }
                if(event_flags) {
                    const auto& s=process.event_flag_stats();
                    std::cout<<"lv2.event_flags creates="<<s.creates<<" destroys="<<s.destroys<<" gets="<<s.gets
                             <<" sets="<<s.sets<<" clears="<<s.clears<<" reaped="<<s.reaped<<" live="<<process.event_flags().size()<<'\n';
                    if(immediate_flags)std::cout<<"lv2.event_immediate waits="<<s.waits<<" trywaits="<<s.trywaits<<" busy="<<s.trywait_busy<<'\n';
                    if(timed_flags)std::cout<<"lv2.event_timed waits="<<s.timed_waits<<" timeouts="<<s.timeouts<<'\n';
                    if(cancel_flags)std::cout<<"lv2.event_cancel calls="<<s.cancels<<" woken=0"<<'\n';
                    for(const auto& f:process.event_flags())std::cout<<"lv2.event_flag id=0x"<<std::hex<<f.id<<" pattern=0x"<<f.pattern<<std::dec<<" protocol="<<f.protocol<<" type="<<f.type<<'\n';
                }
                print_tty(process.tty());
                if(const auto* fs=process.ram_output()) fs->print_capture(std::cout,!summary);
                if(r.cpu.reason==Stop::model_limit && r.syscall==403) std::cout<<"lv2.tty.limit_bytes="<<process.tty_capacity()<<'\n';
                if (imported) {
                    std::cout << "prx.calls=" << process.import_calls() << '\n';
                    if (const auto& observed=process.gcm_init_probe(); observed) {
                        const auto& g=*observed;
                        std::cout << "gcm.init=" << (process.gcm_first_segment()?"bounded-first-segment":"unimplemented") << " out=0x" << std::hex << g.output << " cmd=0x" << g.command_bytes
                                  << " io_bytes=0x" << g.io_bytes << " io_ea=0x" << g.io_address << std::dec << '\n'
                                  << "gcm.probe.out_writable=" << g.output32_writable << " window32=" << g.window32
                                  << " io_ea_1m=" << g.io_address_1m << " io_size_1m=" << g.io_size_1m
                                  << " cmd_within_io=" << g.command_within_io << " io_readable=" << g.io_readable
                                  << " io_writable=" << g.io_writable << '\n';
                    }
                    if(const auto& g=process.gcm_first_segment();g) {
                        std::cout<<"gcm.segment ctx=0x"<<std::hex<<g->context<<" begin=0x"<<g->io+GcmFirstSegment::first_begin
                                 <<" end=0x"<<g->io+GcmFirstSegment::first_end<<" callback=0x"<<g->callback
                                 <<" ctrl=0x"<<Memory::rsx_context_base+0x40<<" table=0x"<<g->offset_table
                                 <<" local_bytes=0x"<<g->local_bytes<<std::dec<<" irq_thread=0 renderer=0 frame=0\n";
                        if(process.gcm_callback_blocked())std::cout<<"gcm.callback=unsupported-segment-rollover\n";
                    }
                    if(const auto& v=process.virtual_video();v) {
                        std::cout<<"video.virtual=1 resolution_id="<<unsigned(v->resolution)<<" scan="<<unsigned(v->scan)
                                 <<" aspect="<<unsigned(v->aspect)<<" refresh_mask="<<v->refresh<<" pitch="<<v->pitch
                                 <<" state_queries="<<v->state_queries<<" configurations="<<v->configurations
                                 <<" config_queries="<<v->config_queries<<" host_display=0 frame=0\n";
                    }
                    if(const auto& d=process.display_setup();d) {
                        std::cout<<"display.setup requested_flip_mode="<<d->requested_flip_mode.value_or(0)
                                 <<" mode_requests="<<d->mode_requests<<" buffer_updates="<<d->buffer_updates
                                 <<" flip_completed=0 irq=0 frame=0\n";
                        for(unsigned i=0;i<d->buffers.size();++i) if(const auto& b=d->buffers[i];b)
                            std::cout<<"display.buffer id="<<i<<" offset=0x"<<std::hex<<b->offset<<std::dec
                                     <<" pitch="<<b->pitch<<" width="<<b->width<<" height="<<b->height<<'\n';
                    }
                    if(const auto& registry=process.sysutil_registry();registry) {
                        std::cout<<"sysutil.registry registrations="<<registry->registrations<<" unregistrations="<<registry->unregistrations
                                 <<" callback_dispatch=0 event_source=0\n";
                        for(unsigned i=0;i<registry->slots.size();++i) if(const auto& slot=registry->slots[i];slot)
                            std::cout<<"sysutil.callback slot="<<i<<" descriptor=0x"<<std::hex<<slot->descriptor
                                     <<" userdata=0x"<<slot->userdata<<std::dec<<'\n';
                    }
                    if(const auto& queue=process.sysutil_pending();queue) {
                        std::cout<<"sysutil.pending count="<<queue->pending<<" empty_polls="<<queue->empty_polls
                                 <<" blocked_polls="<<queue->blocked_polls<<" dispatch=0 event_source=0\n";
                    }
                    if(const auto& flip=process.flip_waiting();flip) {
                        std::cout<<"gcm.flip_status="<<(flip->status_known?"waiting":"unknown")
                                 <<" resets="<<flip->resets<<" waiting_queries="<<flip->waiting_queries
                                 <<(process.flip_append()?" executed=0 completed=0 irq=0 frame=0\n":" submitted=0 completed=0 irq=0 frame=0\n");
                    }
                    if(const auto& append=process.flip_append();append) {
                        std::cout<<"gcm.flip_append commands="<<append->commands<<" last_ea=0x"<<std::hex<<append->last_ea
                                 <<std::dec<<" last_id="<<append->last_id<<" completed=0 irq=0 frame=0\n";
                        if(mem.has_rsx_context())std::cout<<"gcm.fifo_pointers guest_put=0x"<<std::hex<<mem.read(Memory::rsx_context_base+0x40,4)<<" consumer_get=0x"<<mem.read(Memory::rsx_context_base+0x44,4)<<std::dec<<"\n";
                    }
                    if(const auto& raster=process.rsx_raster_state();raster) {
                        std::cout<<"rsx.raster_state packets="<<raster->packets<<" writes="<<raster->writes
                                 <<" renderer=0 frame=0\n";
                        const auto show=[&](const char* name,const auto& word){
                            if(word)std::cout<<"rsx.raster_state "<<name<<"=0x"<<std::hex<<*word<<std::dec<<'\n';
                        };
                        show("color_mask",raster->color_mask);show("mrt_mask",raster->mrt_mask);
                        show("viewport_horizontal",raster->viewport_horizontal);show("viewport_vertical",raster->viewport_vertical);
                        show("clip_min",raster->clip_min);show("clip_max",raster->clip_max);
                        show("clear_color",raster->clear_color);show("depth_test",raster->depth_test);show("depth_func",raster->depth_func);
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.raster_reject io=0x"<<std::hex<<reject->io<<" header=0x"<<reject->header
                                     <<" method=0x"<<reject->method<<" value=0x"<<reject->value<<std::dec
                                     <<" staged_packets="<<reject->staged_packets<<" staged_writes="<<reject->staged_writes<<" committed=0\n";
                    }
                    if(const auto& transform=process.rsx_transform_state();transform) {
                        std::cout<<"rsx.transform_state packets="<<transform->packets<<" writes="<<transform->writes
                                 <<" uploaded_instructions="<<transform->uploaded_instructions<<" execution=0 frame=0\n";
                        if(transform->load)std::cout<<"rsx.transform_load="<<*transform->load<<"\n";
                        if(transform->start)std::cout<<"rsx.transform_start="<<*transform->start<<"\n";
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.transform_reject staged_packets="<<reject->staged_transform_packets
                                     <<" staged_writes="<<reject->staged_transform_writes<<" committed=0\n";
                    }
                    if(const auto& params=process.rsx_shader_parameters();params) {
                        std::cout<<"rsx.shader_parameters packets="<<params->packets<<" writes="<<params->writes
                                 <<" uploaded_constants="<<params->uploaded_constants<<" execution=0 frame=0\n";
                        if(params->input_mask)std::cout<<"rsx.input_mask=0x"<<std::hex<<*params->input_mask<<std::dec<<"\n";
                        if(params->output_mask)std::cout<<"rsx.output_mask=0x"<<std::hex<<*params->output_mask<<std::dec<<"\n";
                        if(params->requested_timeout)std::cout<<"rsx.requested_timeout=0x"<<std::hex<<*params->requested_timeout<<std::dec<<"\n";
                        if(params->constant_load)std::cout<<"rsx.constant_load="<<*params->constant_load<<"\n";
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.parameter_reject staged_packets="<<reject->staged_parameter_packets
                                     <<" staged_writes="<<reject->staged_parameter_writes<<" committed=0\n";
                    }
                    if(const auto& arrays=process.rsx_vertex_arrays();arrays) {
                        std::cout<<"rsx.vertex_arrays packets="<<arrays->packets<<" writes="<<arrays->writes
                                 <<" fetch=0 frame=0\n";
                        for(unsigned i=0;i<arrays->attributes.size();++i){
                            const auto& a=arrays->attributes[i];
                            if(a.format) {
                                std::cout<<"rsx.vertex_array index="<<i<<" format=0x"<<std::hex<<*a.format<<std::dec
                                         <<" element="<<a.element_bytes<<" stride="<<a.stride<<" capacity="<<a.capacity;
                                if(a.offset)std::cout<<" offset=0x"<<std::hex<<*a.offset<<std::dec;
                                std::cout<<'\n';
                            }
                        }
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.vertex_reject staged_packets="<<reject->staged_vertex_packets
                                     <<" staged_writes="<<reject->staged_vertex_writes<<" committed=0\n";
                    }
                    if(const auto& fragment=process.rsx_fragment_binding();fragment) {
                        std::cout<<"rsx.fragment_binding packets="<<fragment->packets<<" writes="<<fragment->writes
                                 <<" execution=0 frame=0\n";
                        if(fragment->address)std::cout<<"rsx.fragment_address=0x"<<std::hex<<*fragment->address<<std::dec<<"\n";
                        if(fragment->local_offset)std::cout<<"rsx.fragment_local_offset=0x"<<std::hex<<*fragment->local_offset<<std::dec<<"\n";
                        if(fragment->control)std::cout<<"rsx.fragment_control=0x"<<std::hex<<*fragment->control<<std::dec<<"\n";
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.fragment_reject staged_packets="<<reject->staged_fragment_packets
                                     <<" staged_writes="<<reject->staged_fragment_writes<<" committed=0\n";
                    }
                    if(const auto& surface=process.rsx_surface_state();surface) {
                        std::cout<<"rsx.surface_state packets="<<surface->packets<<" writes="<<surface->writes
                                 <<" complete="<<surface->complete<<" width="<<surface->width<<" height="<<surface->height
                                 <<" color_span="<<surface->color_span<<" depth_span="<<surface->depth_span<<" render=0 frame=0\n";
                        for(unsigned i=0;i<surface->dma.size();++i) if(surface->dma[i]){
                            std::cout<<"rsx.surface_binding index="<<i<<" dma=0x"<<std::hex<<*surface->dma[i];
                            if(surface->offset[i])std::cout<<" offset=0x"<<*surface->offset[i];
                            std::cout<<std::dec;
                            if(surface->pitch[i])std::cout<<" pitch="<<*surface->pitch[i];
                            std::cout<<'\n';
                        }
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.surface_reject staged_packets="<<reject->staged_surface_packets
                                     <<" staged_writes="<<reject->staged_surface_writes<<" staged_complete="<<reject->staged_surface_complete<<" committed=0\n";
                    }
                    if(const auto& clear=process.rsx_clear_state();clear) {
                        std::cout<<"rsx.clear_state packets="<<clear->packets<<" writes="<<clear->writes
                                 <<" clears="<<clear->clears<<" color_pixels="<<clear->color_pixels
                                 <<" depth_pixels="<<clear->depth_pixels<<" draw=0 frame=0\n";
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.clear_reject staged_packets="<<reject->staged_clear_packets
                                     <<" staged_operations="<<reject->staged_clear_operations
                                     <<" staged_color_pixels="<<reject->staged_color_pixels
                                     <<" staged_depth_pixels="<<reject->staged_depth_pixels<<" committed=0\n";
                    }
                    if(const auto& primitive=process.rsx_primitive_state();primitive) {
                        std::cout<<"rsx.primitive_state packets="<<primitive->packets<<" writes="<<primitive->writes
                                 <<" invalidations="<<primitive->invalidations<<" draw=0 frame=0\n";
                        const auto show=[&](const char* name,const auto& word){
                            if(word)std::cout<<"rsx.primitive_state "<<name<<"=0x"<<std::hex<<*word<<std::dec<<'\n';
                        };
                        show("point_size",primitive->point_size);show("line_width",primitive->line_width);
                        show("line_smooth",primitive->line_smooth);show("line_stipple",primitive->line_stipple);
                        show("line_stipple_pattern",primitive->line_stipple_pattern);
                        show("polygon_smooth",primitive->polygon_smooth);show("polygon_stipple",primitive->polygon_stipple);
                        show("front_polygon_mode",primitive->front_polygon_mode);show("back_polygon_mode",primitive->back_polygon_mode);
                        if(primitive->polygon_stipple_pattern)std::cout<<"rsx.polygon_stipple_words=32\n";
                        if(const auto& reject=process.rsx_state_reject();reject)
                            std::cout<<"rsx.primitive_reject staged_packets="<<reject->staged_primitive_packets
                                     <<" staged_writes="<<reject->staged_primitive_writes<<" staged_invalidations="
                                     <<reject->staged_invalidations<<" committed=0\n";
                    }
                    if(const auto& points=process.rsx_point_bridge();points) {
                        std::cout<<"rsx.point_bridge renderer_calls="<<points->renderer_calls<<" committed_draws="<<points->committed_draws
                                 <<" renderer_missing="<<points->renderer_missing<<" renderer_refused="<<points->renderer_refused
                                 <<" padding_refused="<<points->padding_refused<<" frame=0\n";
                    }
                    const auto& hooks=process.exitspawn_descriptors();
                    for (unsigned i=0;i<2;++i) if (hooks[i])
                        std::cout << (i?"prx.at_Exitspawn.descriptor=0x":"prx.atexitspawn.descriptor=0x")
                                  <<std::hex<<hooks[i]<<std::dec<<'\n';
                    if (const auto* imp=process.imports().at_trap(r.cpu.pc);
                        imp && r.cpu.opcode==0x44000002 && imp->nid==r.cpu.detail) {
                        if (r.cpu.reason==Stop::model_limit && imp->kind()==PrxKind::process_exit &&
                            (hooks[0] || hooks[1])) std::cout << "prx.exit_blocked=registered-exitspawn-hooks\n";
                        if (r.cpu.reason==Stop::guest_exit)
                            std::cout << "prx.exit=" << imp->library << ":0x" << std::hex << imp->nid << std::dec << '\n';
                        if (r.cpu.reason==Stop::unhandled_import || r.cpu.reason==Stop::model_limit ||
                            r.cpu.reason==Stop::memory)
                            std::cout << (r.cpu.reason==Stop::unhandled_import?"prx.unhandled=":"prx.fault=")
                                      << imp->library << ":0x" << std::hex << imp->nid << std::dec << '\n';
                    }
                }
                if (cell_thread) std::cout << "ppu.main_tls_initialized=" << process.tls_ready() << '\n';
                if (process.clock_us()) std::cout << "lv2.virtual_us=" << process.clock_us() << '\n';
                if (r.cpu.reason == Stop::timer_wait)
                    std::cout << "lv2.wait_until_us=" << *process.wake_us() << '\n';
                if (r.cpu.reason == Stop::guest_exit) {
                    std::cout << "lv2.exit_status=" << r.exit_status << '\n';
                    return r.exit_status == 0 ? 0 : 1;
                }
                if (r.cpu.reason == Stop::unhandled_syscall) {
                    std::cout << "lv2.unhandled_id=" << r.syscall << '\n';
                }
                return 1;
            }
            const auto r = ppu.run(mem, budget);
            print(r);
            std::cout << "ppu.r3=" << ppu.gpr[3] << '\n';
            return r.reason == Stop::syscall ? 0 : 1;
        }
        if (command == "--spu-elf" || command == "--spu-elf-legacy-name") {
            const auto data = read_file(input_path(argv[2]), 4 * 1024 * 1024,InputProfile::spu_elf);
            Spu spu;
            const auto elf = load_spu_elf(data, spu.local, command == "--spu-elf-legacy-name"
                ? SpuElfNoteProfile::legacy_fixed32 : SpuElfNoteProfile::strict);
            if (!elf) {
                std::cerr << "spu-elf: " << name(elf.status);
                if (elf.index) std::cerr << " (index " << *elf.index << ')';
                std::cerr << '\n';
                return 1;
            }
            spu.pc = elf.entry;
            const auto r = spu.run(budget);
            print(r);
            std::cout << "spu.r3=" << spu.gpr[3][0] << ',' << spu.gpr[3][1] << ',' << spu.gpr[3][2]
                      << ',' << spu.gpr[3][3] << '\n';
            return r.reason == Stop::signal ? 0 : 1;
        }
        if (command == "--spu") {
            const auto data = read_file(input_path(argv[2]), Spu::local_size,InputProfile::spu_raw);
            if ((data.size() % 4) != 0) throw std::runtime_error("raw SPU input must be word-aligned");
            Spu spu;
            spu.local.copy(0, data);
            const auto r = spu.run(budget);
            print(r);
            return r.reason == Stop::signal ? 0 : 1;
        }
        return usage();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

