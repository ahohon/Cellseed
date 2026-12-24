"""Non-production metadata policy model with negative controls.
No parser, guest memory, hardware calibration, or host effects.
"""
from dataclasses import dataclass, replace
from enum import Enum, auto
class Mode(Enum):
    STRICT=auto()
    REFERENCE_INIT_IDEAL_RNE=auto()
class Origin(Enum):
    UNKNOWN=auto()
    REFERENCE_INIT=auto()
    GUEST=auto()
REF={0x183c:0,0x310:0,0x304:0,0x374:0,0x348:0,0x328:0,0x300:1,0x36c:0}
COLS=tuple(REF)
@dataclass(frozen=True)
class State:
    generation:int
    mode:Mode
    slots:tuple
    taint:frozenset
def init(generation,mode):
    assert generation>0
    source=Origin.REFERENCE_INIT if mode==Mode.REFERENCE_INIT_IDEAL_RNE else Origin.UNKNOWN
    slots=tuple((REF[m] if source==Origin.REFERENCE_INIT else None,source) for m in COLS)
    return State(generation,mode,slots,frozenset())
def write(state,m,v):
    if m not in REF or v not in (0,1): return None
    a=list(state.slots); a[COLS.index(m)]=(v,Origin.GUEST)
    return replace(state,slots=tuple(a))
def draw(state,font,independent_non_toggle_state_proven):
    if not independent_non_toggle_state_proven: return None
    vals=dict(zip(COLS,state.slots)); need=dict(REF)
    need[0x310]=int(font); need.pop(0x300)
    # This gate only covers toggles. All other state, exact role and buffer
    # snapshots, and draw/timing requirements are independent obligations.
    if any(vals[m][0]!=v for m,v in need.items()): return None
    if font and any(vals[m][1]!=Origin.GUEST for m in (0x310,0x374)):
        return None
    dv,src=vals[0x300]
    if dv not in (0,1): return None
    t=set(state.taint)
    if any(o==Origin.REFERENCE_INIT for _,o in state.slots):
        if state.mode!=Mode.REFERENCE_INIT_IDEAL_RNE: return None
        t.add('UNCALIBRATED_REFERENCE_INIT')
    if dv==1:
        if state.mode!=Mode.REFERENCE_INIT_IDEAL_RNE: return None
        t.add('UNCALIBRATED_DITHER_QUANTIZATION')
    # Never overwrite raw dither=1 with 0. Existing ideal shader/raster model
    # taints remain distinct. Output is staged only.
    return replace(state,taint=frozenset(t))
def txn(state,expected_generation,ops,backend_success):
    if state.generation!=expected_generation:return state,False
    cur=state
    for op in ops:
        if op[0]=='write':cur=write(cur,*op[1:])
        elif op[0]=='draw':cur=draw(cur,*op[1:])
        else:return state,False
        if cur is None:return state,False
    return (cur,True) if backend_success else (state,False)
geo=('draw',False,True)
font=('draw',True,True)
fontset=[('write',0x310,1),('write',0x374,0)]
strict=init(1,Mode.STRICT); reference=init(1,Mode.REFERENCE_INIT_IDEAL_RNE)
def rejected(initial,ops,gen=1,backend=True):
    s,ok=txn(initial,gen,ops,backend)
    assert not ok and s is initial
rejected(strict,[geo])
ops=[('write',m,0) for m in COLS]+[geo]
s,ok=txn(strict,1,ops,True)
assert ok and not s.taint and all(o==Origin.GUEST for _,o in s.slots)
rejected(strict,[('write',m,v) for m,v in REF.items()]+[geo]) # explicit dither 1 unsupported strict
good,ok=txn(reference,1,[geo,geo,*fontset,font],True)
assert ok and good.slots[COLS.index(0x300)]==(1,Origin.REFERENCE_INIT)
assert good.taint=={'UNCALIBRATED_REFERENCE_INIT','UNCALIBRATED_DITHER_QUANTIZATION'}
assert reference.taint==frozenset()
for m in COLS:
    rejected(reference,[('write',m,2),geo])
    if m!=0x300: rejected(reference,[('write',m,1),geo])
    # late rejection after staged geometry
    rejected(reference,[geo,*fontset,('write',m,7),font])
rejected(reference,[geo,font]) # missing explicit font blend/logic transition
rejected(reference,[geo,('write',0x310,1),font]) # missing explicit logic-off
rejected(reference,[('draw',False,False)]) # other state cannot be bypassed
rejected(reference,[geo],gen=2)
rejected(reference,[geo,*fontset,font],backend=False)
# Explicit guest override wins over reference on a later packet and draw.
good2,ok=txn(reference,1,[('write',0x300,0),geo],True)
assert ok and good2.slots[COLS.index(0x300)]==(0,Origin.GUEST)
assert 'UNCALIBRATED_DITHER_QUANTIZATION' not in good2.taint
# Committed taints are sticky for context generation; no arbitrary reset after
# first batch or renderer failure. A new successful context creates new slots.
good3,ok=txn(good,1,[('write',0x300,0),font],True)
assert ok and good3.taint==good.taint
rejected(good,[geo])
fresh=init(2,Mode.STRICT)
assert fresh.slots==strict.slots and not fresh.taint and fresh.generation==2
print('PASS strict/default, all explicit guest toggles, ideal provenance, dither bit preserved, stale generation, invalid values, late failure, font transitions, backend rollback and sticky taints')
