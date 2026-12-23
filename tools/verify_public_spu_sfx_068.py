#!/usr/bin/env python3
"""Verify experimental SFX carry advancement with bounded explicit drains."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN
ZERO='00000000,00000000,00000000,00000000'
HIST={'alu':'cb283adb4fdf3f02bf397a661adb5ed82411a2586f4a308e663d3bad7b864d91','fpu':PIN['fpu'][2]}
# Independently replayed, pinned genuine natural boundaries.
STOPS={'alu': 'completed=16521 retired=2535186 bytes=1048524 drained=917580 chunks=7 tail_bytes=130944 special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=9261 reserved_addx=8379 sfh=441 sfx=5497 reserved_sfx=4973 pc=0x16d84 boundary=cumulative-capacity blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 blocker_rhs=00000000,00000000,00000000,00000000 blocker_dest=00000000,00000000,00000000,00000000'}
EXPECTED_GAPS={'alu':[], 'fpu':[8271,8740,9209,9678,12038,12507,14534]}

def main(*, capacity=1048576, call_limit=18000, stops=STOPS, description=__doc__, replay_count=None, extra_first_meta=""):
    parser=argparse.ArgumentParser(description=description)
    parser.add_argument('observer',type=Path)
    parser.add_argument('mode',choices=('alu',));parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path);parser.add_argument('historical_reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,first_count,first_pc=PIN[args.mode]
    original,reference,historical=args.elf.read_bytes(),args.reference.read_bytes(),args.historical_reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha or hashlib.sha256(historical).hexdigest()!=HIST[args.mode]:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    old_lines=historical.splitlines(keepends=True)
    def run(limit,rc=0):
        r=subprocess.run([str(args.observer),args.mode,str(args.elf),str(limit)],capture_output=True,text=True,timeout=900)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference or args.historical_reference.read_bytes()!=historical:
            raise ValueError('external fixture changed')
        if r.returncode!=rc or (not rc and r.stderr):raise ValueError(f'actual observer failed: {r.stderr}')
        return r
    print(f'{args.mode} SHA256={elf_sha}; current ref SHA256={ref_sha}; historical ref SHA256={HIST[args.mode]}')
    first=lines[0]
    meta=f'completed=1 retired={first_count} bytes={len(first)} drained=0 chunks=0 tail_bytes={len(first)} special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=0 reserved_addx=0 sfh=0 sfx=0 reserved_sfx=0{extra_first_meta} pc=0x{first_pc} boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if run(1).stdout!=f'{meta} output_hex={first.hex()}\n':raise ValueError('first call changed')
    actual=run(call_limit if replay_count is None else replay_count).stdout.splitlines()
    if not actual:raise ValueError('no output')
    offset=0;aggregate=bytearray();record_count=0;missing=[];verified_bytes=0
    def compare_records(data, start):
        """Compare every concrete record; known missing references stay unverified."""
        nonlocal verified_bytes
        records=data.splitlines(keepends=True)
        for i,record in enumerate(records,start+1):
            if i>len(lines) or i>len(old_lines) or lines[i-1]!=old_lines[i-1]:
                raise ValueError(f'historical/current record {i} missing or differs')
            expected=lines[i-1]
            if record==expected and b'?' not in expected:
                verified_bytes+=len(record);continue
            if (expected.endswith(b'???????? ???????? ???????? ????????\n') and
                record.split(b' -> ')[0]==expected.split(b' -> ')[0] and len(record)==len(expected)):
                # Validate actual record syntax only, never infer missing expected values.
                tokens=record.split(b' -> ')[1].strip().split()
                if len(tokens)==4 and all(len(t)==8 and all(c in b'0123456789abcdef' for c in t) for t in tokens):
                    missing.append(i);continue
            raise ValueError(f'actual concrete record {i} differs')
        return len(records)
    for i,line in enumerate(actual[:-1],1):
        header,encoded=line.split(' output_hex=',1)
        fields=dict(item.split('=',1) for item in header.split())
        data=bytes.fromhex(encoded)
        if fields!={'chunk':str(i),'bytes':str(len(data))} or not 131072<=len(data)<=262144 or data[-1:]!=b'\n':
            raise ValueError('invalid explicit chunk')
        previous_missing=len(missing)
        record_count+=compare_records(data,record_count)
        end=offset+len(data)
        if missing[previous_missing:]:
            status=f'all concrete records exact, unverified missing reference records {missing[previous_missing:]}'
        else:
            if data!=reference[offset:end] or data!=historical[offset:end]:
                raise ValueError(f'actual chunk {i} byte comparison differs')
            status='exact both references'
        print(f'chunk={i} bytes={len(data)} cumulative={end} SHA256={hashlib.sha256(data).hexdigest()} {status}')
        aggregate.extend(data);offset=end
    meta,tail_hex=actual[-1].split(' output_hex=',1)
    fields=dict(item.split('=',1) for item in meta.split())
    tail=bytes.fromhex(tail_hex);end=offset+len(tail)
    if fields['drained']!=str(offset) or fields['chunks']!=str(len(actual)-1) or fields['tail_bytes']!=str(len(tail)) or fields['bytes']!=str(end):
        raise ValueError('cumulative counters disagree with actual stream')
    if len(tail)>=131072 or end>capacity or (tail and tail[-1:]!=b'\n'):
        raise ValueError('actual retained tail or hard cumulative cap mismatch')
    previous_missing=len(missing)
    record_count+=compare_records(tail,record_count)
    tail_status=f'all concrete exact, missing reference records {missing[previous_missing:]}' if missing[previous_missing:] else 'exact both refs'
    if missing[previous_missing:]==[] and (tail!=reference[offset:end] or tail!=historical[offset:end]):
        raise ValueError('actual retained tail byte comparison differs')
    aggregate.extend(tail)
    completed=int(fields['completed'])
    if len(aggregate)!=end or record_count!=completed or missing!=EXPECTED_GAPS[args.mode]:
        raise ValueError('actual stream record accounting or reference-gap status differs')
    if args.mode not in stops or meta!=stops[args.mode]:
        raise ValueError(f'natural metadata mismatch: {meta}')
    # Negative control changes one concrete first record, checked by the
    # same independent comparison; restore counters after expected refusal.
    first_bad=bytes([aggregate[0]^1])+first[1:]
    try:
        compare_records(first_bad,0)
    except ValueError:
        pass
    else:
        raise ValueError('negative verifier accepted wrong concrete bytes')
    first_missing=missing[0] if missing else completed+1
    contiguous=b''.join(lines[:first_missing-1])
    if aggregate[:len(contiguous)]!=contiguous or aggregate[:len(contiguous)]!=b''.join(old_lines[:first_missing-1]):
        raise ValueError('contiguous exact prefix differs')
    for invalid in ('0',str(call_limit+1),'-1','1x','99999999999',''):
        bad=run(invalid,1)
        if bad.stdout or bad.stderr.strip()!=f'call count outside 1..{call_limit}':raise ValueError('invalid bound accepted')
    print(f'tail={len(tail)} bytes SHA256={hashlib.sha256(tail).hexdigest()} {tail_status}')
    print(f'{meta}; actual aggregate SHA256={hashlib.sha256(aggregate).hexdigest()}; no guest exit')
    if missing:
        print(f'exact contiguous prefix {first_missing-1} records/{len(contiguous)} bytes; all {completed-len(missing)} concrete records/{verified_bytes} bytes exact, {len(missing)} missing records not verified: {missing}')
    else:
        print(f'exact all {completed} records/{end} bytes against both references')
    boundary = {'cumulative-capacity':'natural hard cumulative capacity refusal',
                'unsupported-instruction':'natural unsupported instruction refusal',
                'unsupported-format':'natural unsupported format rejection',
                'historical-format-bound':'explicit historical format boundary before capture',
                'call-limit':'explicit historical caller bound'}[fields['boundary']]
    print(f'one-call unchanged; invalid bounds and negative oracle rejected; sources unchanged; experimental SFX carry compatibility; {boundary} and bounded explicit drains only')
if __name__=='__main__':main()
