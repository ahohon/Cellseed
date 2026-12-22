"""Translate and execute both guest shader binaries for one bounded offscreen reference draw."""
import argparse, math, os, subprocess, sys, tempfile
from pathlib import Path
from fp import bind,bounded,Unsupported,TextureProgram
from precision_policy import require_strict_rgba8,PrecisionMismatch

def call(argv,limit=80000):
    with tempfile.TemporaryFile() as out,tempfile.TemporaryFile() as err:
        proc=subprocess.run([str(x) for x in argv],stdin=subprocess.DEVNULL,stdout=out,stderr=err,timeout=45)
        if out.tell()>limit or err.tell()>2*1024*1024: raise RuntimeError("excessive tool/driver output")
        out.seek(0);err.seek(0);body=out.read();diag=err.read().decode(errors="replace")
        if proc.returncode or "VUID-" in diag or "validation error" in diag.lower():
            raise RuntimeError("worker/tool failed: "+(diag+" "+body.decode(errors="replace"))[-1400:])
        return body,diag

def build(source,stage,root,cc,val):
    p=root/("guest."+stage);p.write_text(source)
    obj=root/(stage+".spv")
    call([cc,"-V","--target-env","vulkan1.0",p,"-o",obj])
    call([val,"--target-env","vulkan1.0",obj])
    return obj

def execute(vpfile,fpbind,local,*,worker,compiler="glslangValidator",validator="spirv-val",cpu=False):
    fifo, memory = bounded(fpbind,84), bounded(local,4096)
    program=bind(fifo,memory)
    # Freeze all public inputs before running subprocesses. No option to supply a replacement module.
    vp=bounded(vpfile,144)
    with tempfile.TemporaryDirectory(prefix="cellseed-fp-mov-") as directory:
        root=Path(directory);vpfile=root/"guest.vp";vpfile.write_bytes(vp)
        source,_=call([worker,"vertex",vpfile,program.source]);inputs,_=call([worker,"inputs",vpfile,program.source])
        samples=[[float(x) for x in line.split()] for line in inputs.splitlines()]
        if len(samples)!=16 or any(len(v)!=4 for v in samples): raise RuntimeError("invalid private interpolation data")
        def unorm(x):
            if not math.isfinite(x) or not 0<=x<=1:raise Unsupported("software verifier only accepts finite normalized sample values")
            scaled=255*x
            if scaled-math.floor(scaled)==0.5:raise Unsupported("UNORM tie outside fixture")
            return math.floor(scaled+0.5)
        expected=bytes(unorm(x) for v in samples for x in program.evaluate(v))
        vert=build(source.decode("ascii"),"vert",root,compiler,validator)
        frag=build(program.glsl(),"frag",root,compiler,validator)
        if isinstance(program, TextureProgram):
            state, snapshot = root/"texture.fifo", root/"local.bin"
            state.write_bytes(fifo[:60])
            snapshot.write_bytes(memory)
            command = [worker, "render-texture", vert, frag, state, snapshot]
        else:
            command = [worker, "render", vert, frag]
        raw,diag=call(command+(["--require-cpu"] if cpu else []))
        rgba=bytes.fromhex(raw.decode("ascii"))
        # No tolerant raw-byte mode: unlike the separate TEX+MUL precision
        # harness, this replay entry point has no measured f32/UINT probes.
        try:require_strict_rgba8(expected,rgba)
        except PrecisionMismatch as error:raise RuntimeError(str(error)) from error
        return rgba,program,diag

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for n in ("vp_prefix","fp_bind","local"):parser.add_argument(n,type=Path)
    parser.add_argument("--worker",default=str(Path(__file__).resolve().parent/"build"/("worker.exe" if os.name=="nt" else "worker")))
    parser.add_argument("--compiler",default="glslangValidator");parser.add_argument("--validator",default="spirv-val")
    parser.add_argument("--require-cpu",action="store_true");parser.add_argument("--out",type=Path)
    a=parser.parse_args()
    rgba,p,diag=execute(a.vp_prefix,a.fp_bind,a.local,worker=a.worker,compiler=a.compiler,validator=a.validator,cpu=a.require_cpu)
    if a.out:
        with a.out.open("xb") as f:f.write(rgba)
    print(diag.strip());print(f"source={p.source} lanes={p.lanes} GPU=CPU=16/16 RGBA8")
if __name__=="__main__":
    try:main()
    except (ValueError,OSError,RuntimeError,subprocess.TimeoutExpired) as e:
        print(f"FP replay: {e}",file=sys.stderr);sys.exit(1)
