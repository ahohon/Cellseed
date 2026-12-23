#!/usr/bin/env python3
import pathlib,re,sys
from test_ppu_fmadd_oracle import oracle as oracle64
from test_ppu_fmadds_oracle import oracle as oracle32,promote
from test_ppu_vrsqrte_model_oracle import analytical
from test_ppu_vrefp_model_oracle import analytical as recip

def unpromote(x):
    sign=(x>>63)<<31; exp=(x>>52)&2047; frac=x&((1<<52)-1)
    if not exp and not frac:return sign
    if 897<=exp<=1150:return sign|((exp-896)<<23)|(frac>>29)
    if 874<=exp<=896:return sign|(((1<<52)|frac)>>(926-exp))
    raise ValueError(f'not a finite exact binary32: {x:x}')

counts={'FMADD':0,'FMADDS':0,'VRSQRTEFP':0,'MFOCRF':0,'consumer':0,'CROR':0,'VREFP':0};pending=None
for line in pathlib.Path(sys.argv[1]).read_text().splitlines():
    if line.startswith('VREFP model pc='):
        fields=dict(re.findall(r'(\w+)=(budget|[0-9a-f,]+)',line))
        a=[int(x,16) for x in fields['source'].split(',') if x];b=[int(x,16) for x in fields['result'].split(',') if x]
        assert len(a)==len(b)==4 and b==[recip(x) for x in a] and fields['taint']=='1' and fields['stop']=='budget';counts['VREFP']+=1
    elif line.startswith('CROR actual pc='):
        fields=dict(re.findall(r'(\w+)=([0-9a-f]+)',line));get=lambda k:int(fields[k],16)
        opcode=get('opcode');cr=get('CR_before');after=get('CR_after')
        bt,ba,bb=((opcode>>i)&31 for i in (21,16,11));bits=[bool(cr&(1<<(31-j))) for j in range(32)];bits[bt]=bits[ba] or bits[bb];wanted=sum(int(bit)<<(31-j) for j,bit in enumerate(bits))
        assert opcode>>26==19 and (opcode>>1)&1023==449 and not opcode&1 and after==wanted and pending is None
        counts['CROR']+=1
    elif line.startswith('MFOCRF model pc='):
        fields=dict(re.findall(r'(\w+)=([0-9a-f]+)',line));get=lambda k:int(fields[k],16)
        opcode,cr,fxm,mask,rep,target=(get(k) for k in ('opcode','CR','FXM','defined_mask','representative','target'))
        assert pending is None and fxm.bit_count()==1 and fxm==(opcode>>12)&255 and target==(opcode>>21)&31
        assert mask==15<<(4*(fxm.bit_length()-1)) and rep==cr&mask and fields['sticky']=='1'
        pending=(target,mask,rep,get('pc')+4,int(fields['retired']))
        counts['MFOCRF']+=1
    elif line.startswith('MFOCRF defined consumer pc='):
        fields=dict(re.findall(r'(\w+)=([0-9a-f]+)',line));get=lambda k:int(fields[k],16)
        opcode=get('opcode');target,mask,rep,pc,retired=pending
        assert opcode>>26==21 and (opcode>>21)&31==(opcode>>16)&31==target and get('pc')==pc and int(fields['retired'])==retired+1
        sh=(opcode>>11)&31;mb=(opcode>>6)&31;me=(opcode>>1)&31;wanted=0
        for bit in range(64):
            selected=(31-me<=bit<=31-mb) if mb<=me else (bit>=31-me or bit<=31-mb)
            if selected:
                origin=(bit%32-sh)%32;assert mask&(1<<origin)
                if rep&(1<<origin):wanted|=1<<bit
        assert get('result')==wanted and fields['pending']=='0' and fields['sticky']=='1'
        pending=None;counts['consumer']+=1
    elif line.startswith('VRSQRTEFP model pc='):
        fields=dict(re.findall(r'(\w+)=(budget|[0-9a-f,]+)',line))
        a=[int(x,16) for x in fields['source'].split(',') if x];b=[int(x,16) for x in fields['result'].split(',') if x]
        assert len(a)==len(b)==4 and b==[analytical(x) for x in a] and fields['taint']=='1' and fields['stop']=='budget';counts['VRSQRTEFP']+=1
    elif line.startswith('FMADD actual ') or line.startswith('FMADDS actual '):
        op=line.split()[0];fields=dict(re.findall(r'(\w+)=(budget|[0-9a-f]+)',line));get=lambda k:int(fields[k],16)
        a,c,b=(get(k) for k in ('A','C','B'));flags=get('FPSCR_before');cr=get('CR_before');opcode=get('opcode')
        if op=='FMADDS':
            raw=tuple(unpromote(x) for x in (a,c,b));assert tuple(promote(x) for x in raw)==(a,c,b);wanted,fs,admit=oracle32(*raw,flags)
        else:wanted,fs,admit=oracle64(a,c,b,flags)
        wanted_cr=(cr&0xf0ffffff)|((fs>>4)&0x0f000000) if opcode&1 else cr
        assert admit and fields['stop']=='budget' and (get('result'),get('FPSCR_after'),get('CR_after'))==(wanted,fs,wanted_cr),line
        counts[op]+=1
assert pending is None and counts=={'FMADD':9785,'FMADDS':36397,'VRSQRTEFP':1027,'MFOCRF':32,'consumer':32,'CROR':8,'VREFP':1},counts
print('Independent trace oracle validates 9785 FMADD,36397 FMADDS,1027 analytical VRSQRTEFP vectors,32 MFOCRF masks,32 immediately proven consumers 8 CROR and 1 analytical VREFP vector, no undefined bit consumed')
