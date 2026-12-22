#!/usr/bin/env python3
"""Read-only inventory of finalized PSL1GHT function import stubs in plaintext ELF."""
import argparse
import json
import os
import re
import stat
import struct
import sys
from pathlib import Path

MAX_FILE = 64 * 1024 * 1024
MAX_IMPORTS = 4096
MAX_MODULES = 128
U32_END = 1 << 32
# Names (not function implementations) evidenced by PSL1GHT exports.h/config.h.
CATALOG = {
    "cellGcmSys": {0x15BAE46B: "gcmInitBodyEx", 0xA53D12AE: "gcmSetDisplayBuffer",
                   0x72A577CE: "gcmGetFlipStatus", 0xDC09357E: "gcmSetFlip"},
    "sysPrxForUser": {0x744680A2: "sysThreadInitialzeTLS", 0x8461E528: "sysGetSystemTime", 0xE6F2C1E7: "sysProcessExit",
                      0x1573DC3F: "sysLwMutexLock", 0x1BC200F4: "sysLwMutexUnlock",
                      0x2C847572: "sysProcessAtExitSpawn", 0x2F85C0EF: "sysLwMutexCreate",
                      0x350D454E: "sysThreadGetId", 0x42B23552: "sysPrxRegisterLibrary",
                      0x96328741: "sysProcess_At_ExitSpawn", 0xA2C7BA64: "sysProcessExitSpawnWithLevel",
                      0xC3476D0C: "sysLwMutexDestroy",
                      0x6BF66EA7: "sysMemcpy", 0x68B9B011: "sysMemset",
                      0x27427742: "sysMemmove", 0x2D36462B: "sysStrlen"},
    "sys_io": {0x1CF98800: "ioPadInit", 0x8B72CDA1: "ioPadGetData"},
    "cellSysutil": {0x0BAE8772: "videoConfigure", 0x189A74DA: "sysUtilCheckCallback", 0xE558748D: "videoGetResolution"},
}
REQUIRED = (b".lib.stub", b".rodata.sceFNID", b".data.sceFStub", b".rodata.sceResident",
            b".sys_proc_prx_param")


class InventoryError(ValueError):
    pass


def need(test, message):
    if not test:
        raise InventoryError(message)


def fits(off, n, limit):
    return 0 <= off <= limit and 0 <= n <= limit - off


def inventory(data):
    size = len(data)
    need(64 <= size <= MAX_FILE, "file length outside profile")
    need(data[:7] == b"\x7fELF\x02\x02\x01", "expected plaintext big-endian ELF64")
    need(data[7] == 102, "expected finalized CELL_LV2 OSABI (102); unprocessed images unsupported")
    typ, machine, ver, _, ph, sh, _, hs, ps, pn, ss, sn, names = struct.unpack_from(">HHIQQQIHHHHHH",data,16)
    need((typ,machine,ver,hs,ps,ss)==(2,21,1,64,56,64), "expected standard PPC64 ET_EXEC headers")
    need(0 < pn <= 256 and 0 < sn <= 1024 and 0 < names < sn, "ELF table counts outside profile")
    need(ph >= hs and sh >= hs and fits(ph,pn*ps,size) and fits(sh,sn*ss,size), "ELF table outside file")

    segs = []
    prx_segments = []
    for i in range(pn):
        ty, flags, off, va, _, fs, ms, align = struct.unpack_from(">IIQQQQQQ",data,ph+ps*i)
        if ty == 0x60000002:
            prx_segments.append((va,off,fs,ms,flags,align))
        if ty != 1:
            continue
        need(fits(off,fs,size) and fs <= ms and fits(va,ms,U32_END), "invalid PT_LOAD extent")
        if ms:
            need(align < 2 or (align & (align-1) == 0 and va % align == off % align), "PT_LOAD alignment mismatch")
            segs.append((va, va+ms, fs, off, flags))
    segs.sort()
    need(all(a[1] <= b[0] for a,b in zip(segs,segs[1:])), "ambiguous PT_LOAD mappings")
    def section(i):
        return struct.unpack_from(">IIQQQQIIQQ",data,sh+ss*i)

    _, ty, _, _, so, ns, *_ = section(names)
    need(ty==3 and 0 < ns <= (1 << 20) and fits(so,ns,size) and data[so]==0,
         "invalid section-name string table")
    found = {}
    for i in range(1,sn):
        ni, ty, flags, addr, off, n, *_ = section(i)
        need(ni < ns, "section name outside table")
        end = data.find(b"\0", so+ni, so+min(ns,ni+257))
        need(end>=0, "missing or overlong ELF section name")
        name = data[so+ni:end]
        if name not in REQUIRED:
            continue
        need(name not in found, "duplicate required section")
        need(ty==1 and flags & 2 and n and fits(off,n,size) and fits(addr,n,U32_END), "invalid import section")
        # A section is accepted only when its address, bytes and permissions agree
        # with one file-backed load, not a BSS tail or arbitrary metadata offset.
        matching = [fl for va, _, fs, po, fl in segs if addr>=va and fits(addr-va,n,fs)
                    and po+(addr-va)==off and fl & 4]
        need(len(matching)==1, "section is not file-backed at its advertised VA")
        if name==b".data.sceFStub":
            need(flags & 1 and matching[0] & 2, "stub slots must be writable")
        for begin,length in ((0,hs),(ph,pn*ps),(sh,sn*ss),(so,ns)):
            need(off+n<=begin or begin+length<=off, "import section overlaps ELF metadata")
        found[name]=(addr,off,n)
    need(len(found)==len(REQUIRED), "missing section: stripped or different import layout")
    for axis, description in ((0,"VA"),(1,"file")):
        extents=sorted((v[axis],v[axis]+v[2]) for v in found.values())
        need(all(a[1]<=b[0] for a,b in zip(extents,extents[1:])), "overlapping import sections: "+description)
    def pos(sec, va, n):
        base, off, length=found[sec]
        need(va >= base and fits(va-base,n,length), "record reference outside "+sec.decode("ascii"))
        return off+(va-base)

    rec, fn, slots, resident, prx = REQUIRED
    pv,pp,pn=found[prx]
    need(len(prx_segments)==1 and prx_segments[0][:4]==(pv,pp,pn,pn), "PRX parameter segment/section mismatch")
    need(pn in (40,64) and struct.unpack_from(">III",data,pp)==
         (pn,0x1b434cec,4 if pn==64 else 2), "unsupported PRX-parameter header")
    if pn==64:
        need(prx_segments[0][4:]==(0,4) and not (pp|pv)&3, "unsupported PRX v4 segment flags/alignment")
        export,export_end=struct.unpack_from(">II",data,pp+16)
        need(export==export_end and export and not export%4 and
             any(va<=export<=va+fs and fl&4 and not fl&2 for va,_,fs,_,fl in segs),
             "unsupported PRX v4 export span")
        need(struct.unpack_from(">I",data,pp+32)[0]==0x01010000 and not any(data[pp+36:pp+64]),
             "unsupported PRX v4 ABI, extension or reserved fields")
        for sec,(a,_,n) in found.items():
            forbidden=1 if sec==slots else 2
            need(not any(va<=a and fits(a-va,n,fs) and fl&forbidden for va,_,fs,_,fl in segs),
                 "unsupported PRX v4 metadata permissions")
    rb, ro, rn=found[rec]
    need(struct.unpack_from(">II",data,pp+24)==(rb,rb+rn), "PRX import bounds disagree with .lib.stub")
    need(rb%4==0 and rn%44==0 and 0<rn//44<=MAX_MODULES, "unsupported record extent")
    for s in (fn,slots):
        base,_,n=found[s]
        need(base%4==0 and n%4==0 and n//4<=MAX_IMPORTS, "array length or alignment outside profile")
    records, used_names, windows, nids, stubs = [], set(), [], [], []
    total=0
    for ix in range(rn//44):
        h1,h2,count,z1,z2,nameva,fv,sv,*zs=struct.unpack_from(">IHH9I",data,ro+ix*44)
        need((h1,h2)==(0x2c000001,9) and not any((z1,z2,*zs)), "unsupported import-record variant")
        need(count and count <= MAX_IMPORTS-total and fv%4==sv%4==0, "invalid function table count/alignment")
        total+=count
        np=pos(resident,nameva,1)
        ne=data.find(b"\0",np,min(np+129,found[resident][1]+found[resident][2]))
        need(ne>np and re.fullmatch(rb"[A-Za-z0-9_.-]+",data[np:ne]), "invalid library name")
        name=data[np:ne].decode("ascii")
        need(name not in used_names, "duplicate library")
        used_names.add(name)
        fp,sp=pos(fn,fv,count*4),pos(slots,sv,count*4)
        nids.append((fv,fv+count*4))
        stubs.append((sv,sv+count*4))
        windows.append((name,count,fp,sp,sv))

    # The published linker computes each NID count from the next library pointer
    # or array end. Enforce an exact partition, also for the paired slot table.
    for sec,parts in ((fn,nids),(slots,stubs)):
        parts.sort()
        start,_,length=found[sec]
        need(parts[0][0]==start and parts[-1][1]==start+length and
             all(a[1]==b[0] for a,b in zip(parts,parts[1:])), "inconsistent table coverage")

    known,unknown,candidates=0,0,0
    for name,count,fp,sp,sv in windows:
        entries=[]
        for i in range(count):
            nid=struct.unpack_from(">I",data,fp+4*i)[0]
            slot_value=struct.unpack_from(">I",data,sp+4*i)[0]
            symbol=CATALOG.get(name,{}).get(nid)
            candidate=name=="sysPrxForUser" and (nid in (0x8461e528,0x6bf66ea7,0x27427742,0x2d36462b,0x2f85c0ef,0x1573dc3f,0x1bc200f4,0x2c847572,0x96328741,0x350d454e,0xc3476d0c,0xe6f2c1e7) or (pn==64 and nid==0x744680a2))
            candidate=candidate or (name=="cellSysutil" and nid==0xe558748d)
            candidates+=int(candidate)
            known+=int(symbol is not None)
            unknown+=int(symbol is None)
            entries.append({"nid":f"0x{nid:08x}", "symbol":symbol, "name_status":"resolved" if symbol else "unknown",
                            "slot_va":f"0x{sv+4*i:08x}", "slot_value_unverified":f"0x{slot_value:08x}",
                            "runtime_binding":"candidate-not-bound" if candidate else "unsupported"})
        records.append({"library":name,"imports":entries})
    return {"schema":2,"profile":"CELL_LV2-v4-function-stubs-44" if pn==64 else "PSL1GHT-finalized-function-stubs-44","executed":False,
            "function_imports":total,"resolved_names":known,"unknown_names":unknown,
            "runtime_candidates":candidates,"runtime_bound":0,"runtime_unsupported":total-candidates,"libraries":records}


def inspect_file(path):
    # No device reads, unbounded decompression, input updates or guest execution.
    # O_NONBLOCK keeps a FIFO supplied by mistake from hanging on open.
    fd=os.open(path, os.O_RDONLY | getattr(os,"O_NONBLOCK",0) | getattr(os,"O_BINARY",0))
    with os.fdopen(fd,"rb") as f:
        info=os.fstat(f.fileno())
        need(stat.S_ISREG(info.st_mode), "input is not a regular file")
        need(64 <= info.st_size <= MAX_FILE, "file length outside profile")
        data=f.read(min(info.st_size, MAX_FILE)+1)
        need(len(data)==info.st_size, "input changed while reading")
    return inventory(data)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf",type=Path)
    parser.add_argument("--require-bound",action="store_true",help="exit 3 when runtime imports are unsupported")
    args=parser.parse_args()
    try:
        report=inspect_file(args.elf)
    except (OSError,InventoryError) as err:
        print("imports: "+str(err),file=sys.stderr)
        return 2
    print(json.dumps(report,indent=2,ensure_ascii=True))
    return 3 if args.require_bound and report["function_imports"]!=report["runtime_bound"] else 0


if __name__=="__main__":
    sys.exit(main())
