#include "cellseed/prx_import.hpp"
#include <algorithm>
#include <optional>
#include <utility>

namespace cellseed {
namespace {
using U=std::uint64_t;
struct Interval {U begin,end;};
struct Load {U va,off,filesz,memsz,flags;};
bool fits(U start,U n,U limit) {return start<=limit && n<=limit-start;}
bool overlaps(Interval a,Interval b){return a.begin<b.end && b.begin<a.end;}
bool disjoint(std::vector<Interval>& spans) {
    std::sort(spans.begin(),spans.end(),[](auto a,auto b){return a.begin<b.begin;});
    for(std::size_t i=1;i<spans.size();++i) if(overlaps(spans[i-1],spans[i])) return false;
    return true;
}
}
bool PrxImports::callback_target(U entry) const noexcept {
    if (!entry || entry>UINT32_MAX || (entry&3)) return false;
    return std::any_of(file_exec_.begin(),file_exec_.end(),[entry](const auto& range){
        return entry>=range.begin && fits(entry-range.begin,4,range.length);
    });
}
bool PrxImports::callback_module_descriptor(U desc,U entry,U toc) const noexcept {
    return module_opd_validation_ && std::any_of(module_opds_.begin(),module_opds_.end(),[=](const auto& opd){
        return opd.descriptor==desc && opd.entry==entry && opd.toc==toc;
    });
}
const PrxImport* PrxImports::at_trap(U pc) const noexcept {
    if(pc<arena+8 || (pc-arena)%stride!=8) return nullptr;
    auto i=(pc-arena)/stride;
    return i<entries_.size()? &entries_[static_cast<std::size_t>(i)] : nullptr;
}
std::size_t PrxImports::known_count(bool cell_thread,bool gcm_first_segment,bool virtual_video,bool display_setup,bool sysutil_registry,bool sysutil_poll,bool flip_waiting,bool flip_append) const noexcept {
    return static_cast<std::size_t>(std::count_if(entries_.begin(), entries_.end(), [cell_thread,gcm_first_segment,virtual_video,display_setup,sysutil_registry,sysutil_poll,flip_waiting,flip_append](const auto& e){return e.kind()!=PrxKind::unsupported || (cell_thread && e.initialize_tls()) || (gcm_first_segment && e.gcm_first_segment()) || (virtual_video && e.virtual_video()) || (display_setup && e.display_setup()) || (sysutil_registry && e.sysutil_registry()) || (sysutil_poll && e.sysutil_poll()) || (flip_waiting && e.flip_waiting()) || (flip_append && e.flip_append());}));
}
std::size_t PrxImports::thread_pair_known_count(bool sync_services,bool exit_wrapper) const noexcept {
    return static_cast<std::size_t>(std::count_if(entries_.begin(),entries_.end(),[sync_services,exit_wrapper](const auto& e){
        const auto k=e.kind();
        return (sync_services && (k==PrxKind::lwmutex_create || k==PrxKind::lwmutex_lock || k==PrxKind::lwmutex_unlock || k==PrxKind::lwmutex_destroy || k==PrxKind::clock || k==PrxKind::on_exitspawn || k==PrxKind::on_Exitspawn)) || e.initialize_tls() || e.kind()==PrxKind::thread_id ||
               (e.library=="sysPrxForUser" && e.nid==0x24a1ea07) || (exit_wrapper && e.thread_exit_wrapper());
    }));
}
std::string PrxImports::bind(std::span<const std::uint8_t> elf,Memory& mem, bool compact_main) {
    if(initialized_) return "imports already bound";
    const auto rd=[&](U off,unsigned n){
        U value=0;
        for(unsigned j=0;j<n;++j) value=(value<<8)|elf[static_cast<std::size_t>(off+j)];
        return value;
    };
    if(elf.size()<64 || rd(0,8)!=0x7f454c4602020166ull || rd(16,2)!=2 || rd(18,2)!=21 ||
       rd(20,4)!=1 || rd(52,2)!=64 || rd(54,2)!=56) return "expected finalized CELL_LV2 plaintext PPC64 ET_EXEC";
    U phoff=rd(32,8), phnum=rd(56,2);
    if(phoff<64 || !phnum || phnum>256 || !fits(phoff,phnum*56,elf.size())) return "invalid PRX program table";
    std::vector<Load> loads;
    std::vector<Interval> load_spans;
    std::optional<Load> param;
    U param_alignment=0;
    const Interval scratch={arena, U{arena}+capacity*stride};
    if(scratch.end>mem.size()) return "import arena outside guest RAM";
    for(U i=0;i<phnum;++i) {
        const auto h=phoff+56*i, ty=rd(h,4);
        if(ty!=1 && ty!=0x60000002) continue;
        Load p{rd(h+16,8),rd(h+8,8),rd(h+32,8),rd(h+40,8),rd(h+4,4)};
        const bool static_backing=fits(p.va,p.memsz,mem.size()) ||
            (compact_main && ty==1 && p.memsz && (p.flags==0x00400004u || p.flags==0x00600006u) &&
             mem.matches_sparse_image(p.va,p.memsz,bool(p.flags&2u)));
        if(p.filesz>p.memsz || !fits(p.off,p.filesz,elf.size()) || !static_backing)
            return "invalid PRX segment";
        if(ty==0x60000002) {
            if(param) return "ambiguous PRX parameter segment";
            const bool compact_v4=compact_main && p.filesz==64 && p.memsz==64;
            if(!compact_v4 && (p.filesz!=40 || p.memsz!=40)) return "unsupported PRX parameter segment: filesz="+
                std::to_string(p.filesz)+" memsz="+std::to_string(p.memsz)+(compact_main?" (expected 40/40 or 64/64)":" (expected 40/40)");
            if(compact_v4 && (p.flags || rd(h+48,8)!=4 || ((p.va|p.off)&3)))
                return "unsupported PRX v4 segment flags/alignment";
            param=p;param_alignment=rd(h+48,8);
        } else if(p.memsz) {
            Interval span{p.va,p.va+p.memsz};
            if(overlaps(span,scratch)) return "PT_LOAD overlaps reserved import arena";
            loads.push_back(p);
            load_spans.push_back(span);
        }
    }
    if(!param || !disjoint(load_spans)) return "missing PRX parameter segment or ambiguous image";
    auto mapped=[&](U va,U n,U perms,U forbidden=0)->std::optional<U>{
        for(const auto& l:loads) if((l.flags&perms)==perms && !(l.flags&forbidden) && va>=l.va && fits(va-l.va,n,l.filesz))
            return l.off+va-l.va;
        return {};
    };
    const auto pv=param->va, po=param->off;
    const U pn=param->filesz;
    const bool v4=pn==64; // already restricted to --lv2-cell-thread
    if(mapped(pv,pn,4,v4?2:0)!=po || rd(po,4)!=pn || rd(po+4,4)!=0x1b434cec || rd(po+8,4)!=(v4?4u:2u))
        return "unsupported or unmapped PRX parameters";
    if(v4) {
        // Only the baseline ABI with no process GUID/capability extension.
        // +0xc is an informational producer SDK version, not a feature switch.
        if(rd(po+32,4)!=0x01010000) return "unsupported PRX v4 ABI revision";
        if(rd(po+36,8)) return "unsupported PRX v4 GUID or process capability reference";
        if(rd(po+44,4) || rd(po+48,8) || rd(po+56,8)) return "nonzero PRX v4 reserved fields";
        const U first_export=rd(po+16,4), last_export=rd(po+20,4);
        if(first_export!=last_export) return "unsupported PRX v4 nonempty or inverted export span";
        if(!first_export || (first_export&3) || !mapped(first_export,0,4,2))
            return "invalid PRX v4 empty export boundary";
    }
    const U first=rd(po+24,4), end=rd(po+28,4);
    if(first>end || (first&3) || (end-first)%44 || (end-first)/44>128) return "invalid import-record span";
    const bool empty_imports=first==end;
    if(empty_imports){
        // Public PSL1GHT lv2.ld derives both endpoints from the current
        // linker location; an import-free executable can have equal symbols.
        // This is an empty *validated* range, not a bypass for malformed
        // records. For this new subset require the baseline no-export ABI
        // and a real read-only, file-backed boundary (including one-past).
        const auto boundary=[&](U x){
            return x && !(x&3) && !(x>pv && x<pv+pn) && mapped(x,0,4,2).has_value();
        };
        if(!boundary(first))return "invalid empty import boundary";
        const U first_export=rd(po+16,4),last_export=rd(po+20,4);
        if(first_export!=last_export || !boundary(first_export))return "invalid empty-import export boundary";
        if(!v4 && (param->flags || param_alignment!=4 || ((pv|po)&3) ||
           mapped(pv,pn,4,2)!=po || rd(po+32,4)!=0x01010000u || rd(po+36,4)))
            return "unsupported empty-import PRX v2 baseline ABI";
        // The metadata must still be the original loaded read-only bytes;
        // zero slots must not remove every correspondence check with the
        // actual image being bound.
        if(mem.data_prefix(pv,pn,false)!=pn || mem.data_prefix(pv,pn,true))
            return "empty-import parameters do not match loaded image";
        for(U i=0;i<pn;++i)if(mem.read(pv+i,1)!=rd(po+i,1))
            return "empty-import parameters do not match loaded image";
    }
    auto records=mapped(first,end-first,4,(v4||empty_imports)?2:0);
    if(!records) return "import records not fully file-backed";
    std::vector<PrxImport> pending;
    std::vector<Interval> metadata{{pv,pv+pn}};
    if(!empty_imports)metadata.push_back({first,end});
    for(U off=*records;off<*records+end-first;off+=44) {
        if(rd(off,4)!=0x2c000001 || rd(off+4,2)!=9 || rd(off+8,8) || rd(off+28,8) || rd(off+36,8))
            return "unsupported import-record variant";
        U count=rd(off+6,2), nameva=rd(off+16,4), fv=rd(off+20,4), sv=rd(off+24,4);
        if(!count || count>capacity-pending.size() || ((fv|sv)&3)) return "unsupported import count/alignment";
        auto fs=mapped(fv,count*4,4,v4?2:0), ss=mapped(sv,count*4,6,v4?1:0);
        if(!fs || !ss) return "invalid NID or writable slot table";
        metadata.push_back({fv,fv+count*4}); metadata.push_back({sv,sv+count*4});
        std::string lib;
        for(U j=0;j<=128;++j) {
            auto pos=mapped(nameva+j,1,4,v4?2:0);
            if(!pos) return "unmapped import name";
            char c=static_cast<char>(rd(*pos,1));
            if(c==0) break;
            if(j==128 || !((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'))
                return "invalid import name";
            lib.push_back(c);
        }
        if(lib.empty() || !mapped(nameva,lib.size()+1,4,v4?2:0)) return "invalid import name extent";
        metadata.push_back({nameva,nameva+lib.size()+1});
        for(U i=0;i<count;++i) {
            const auto stub=rd(*ss+4*i,4), slot=sv+4*i;
            if(!mem.valid_output(slot,4) || mem.read(slot,4)!=stub || !stub || (stub&3) || !mapped(stub,4,5,v4?2:0))
                return "invalid original function stub or guest slot";
            pending.push_back({lib,static_cast<std::uint32_t>(rd(*fs+4*i,4)),static_cast<std::uint32_t>(slot)});
        }
    }
    if(!disjoint(metadata)) return "overlap between import metadata ranges";
    std::vector<GuestRange> code;
    for (const auto& load:loads) if ((load.flags&1) && load.filesz)
        code.push_back({load.va,load.filesz});
    std::vector<ModuleOpd32> opds;
    if(module_opd_validation_){
        // Primary PSL1GHT __get_opd32 is OPD64+16. Snapshot authentic paired
        // descriptors only in original non-executable file data, with a
        // GOT anchor in the same data load and a validated executable EA.
        // This is explicitly opt-in; legacy bind behavior is unchanged.
        constexpr std::size_t limit=65536;
        bool overflow=false;
        for(const auto& l:loads){
            if(overflow)break;
            if(!(l.flags&4u)||(l.flags&1u)||l.filesz<24)continue;
            for(U x=(8-(l.va&7))&7;x<=l.filesz-24;x+=8){
                const U desc=l.va+x+16;
                if(desc>UINT32_MAX-7)continue;
                const auto entry=rd(l.off+x+16,4),toc=rd(l.off+x+20,4);
                if(!entry||(entry&3)||toc<0x8000||(toc&3)||toc-0x8000<l.va||
                   !fits(toc-0x8000-l.va,4,l.filesz)||
                   rd(l.off+x,8)!=entry||rd(l.off+x+8,8)!=toc)continue;
                if(!std::any_of(code.begin(),code.end(),[entry](const auto& c){
                    return entry>=c.begin&&fits(entry-c.begin,4,c.length);
                }))continue;
                if(opds.size()==limit){opds.clear();overflow=true;break;}
                opds.push_back({static_cast<std::uint32_t>(desc),static_cast<std::uint32_t>(entry),static_cast<std::uint32_t>(toc)});
            }
        }
    }
    // Arena is disjoint from all input load segments and wholly inside the flat RAM.
    // Each entry: two BE u32s (entry, TOC=0), then a real sc and blr.
    for(std::size_t i=0;i<pending.size();++i) {
        const U base=arena+i*stride;
        mem.write(base,4,base+8); mem.write(base+4,4,0);
        mem.write(base+8,4,0x44000002); mem.write(base+12,4,0x4e800020);
        mem.write(pending[i].slot,4,base);
    }
    entries_=std::move(pending); file_exec_=std::move(code); module_opds_=std::move(opds); producer_sdk_=static_cast<std::uint32_t>(rd(po+12,4)); initialized_=true;
    return {};
}
}
