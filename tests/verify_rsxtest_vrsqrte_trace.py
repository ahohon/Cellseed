#!/usr/bin/env python3
import pathlib,re,sys
from test_ppu_fmadd_oracle import oracle as oracle64
from test_ppu_fmadds_oracle import oracle as oracle32,promote
from test_ppu_vrsqrte_model_oracle import analytical

def unpromote(x):
    sign=(x>>63)<<31; exp=(x>>52)&2047; frac=x&((1<<52)-1)
    if not exp and not frac:return sign
    if 897<=exp<=1150:return sign|((exp-896)<<23)|(frac>>29)
    if 874<=exp<=896:return sign|(((1<<52)|frac)>>(926-exp))
    raise ValueError(f'not a finite exact binary32: {x:x}')

counts={'FMADD':0,'FMADDS':0,'VRSQRTEFP':0}
for line in pathlib.Path(sys.argv[1]).read_text().splitlines():
    if line.startswith('VRSQRTEFP model pc='):
        fields=dict(re.findall(r'(\w+)=(budget|[0-9a-f,]+)',line))
        a=[int(x,16) for x in fields['source'].split(',') if x];b=[int(x,16) for x in fields['result'].split(',') if x]
        assert len(a)==len(b)==4 and b==[analytical(x) for x in a] and fields['taint']=='1' and fields['stop']=='budget'
        counts['VRSQRTEFP']+=1
    elif line.startswith('FMADD actual ') or line.startswith('FMADDS actual '):
        op=line.split()[0];fields=dict(re.findall(r'(\w+)=(budget|[0-9a-f]+)',line));get=lambda k:int(fields[k],16)
        a,c,b=(get(k) for k in ('A','C','B'));flags=get('FPSCR_before');cr=get('CR_before');opcode=get('opcode')
        if op=='FMADDS':
            raw=tuple(unpromote(x) for x in (a,c,b));assert tuple(promote(x) for x in raw)==(a,c,b)
            wanted,fs,admit=oracle32(*raw,flags)
        else:wanted,fs,admit=oracle64(a,c,b,flags)
        wanted_cr=(cr&0xf0ffffff)|((fs>>4)&0x0f000000) if opcode&1 else cr
        assert admit and fields['stop']=='budget' and (get('result'),get('FPSCR_after'),get('CR_after'))==(wanted,fs,wanted_cr),line
        counts[op]+=1
assert counts=={'FMADD':4,'FMADDS':15,'VRSQRTEFP':1},counts
print('Independent bigint oracle validates all actual arithmetic: 4 FMADD,15 FMADDS,1 bounded VRSQRTEFP (4 lanes), sticky uncalibrated taint; no physical coefficient claim')
