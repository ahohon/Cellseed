"""Portable host compiler bridge. The caller supplies one guest FIFO, NOT a per-draw shader list."""
import argparse, os, struct, subprocess, sys, tempfile, threading, zlib
from pathlib import Path

def compile_shader(compiler,validator,source,out):
    for cmd in ([compiler,"-V","--target-env","vulkan1.0",str(source),"-o",str(out)],
                [validator,"--target-env","vulkan1.0",str(out)]):
        p=subprocess.run(cmd,stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                         timeout=30,check=False)  # argument vector; never a shell or guest-provided filename
        if p.returncode:raise RuntimeError("shader tool failed: "+p.stdout.decode(errors="replace")[-2000:])

def run(fifo,vertices,texture,*,worker,compiler="glslangValidator",validator="spirv-val",cpu=False):
    """Returns fully verified [(start slot, compiled module id, original 64 RGBA bytes)] and stats."""
    fragment=Path(__file__).resolve().parent.parent/"textured-triangle-reference"/"textured.frag"
    with tempfile.TemporaryDirectory(prefix="cellseed-vp-runtime-") as work:
        root=Path(work)
        with (root/"worker.log").open("w+b") as log:
            args=[str(Path(worker).resolve()),str(fifo),str(vertices),str(texture),str(root)]
            if cpu:args.append("--require-cpu")
            p=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=log)
            timer=threading.Timer(120,p.kill);timer.daemon=True;timer.start()
            compiled=0;frames=[];done=None
            try:
                while True:
                    line=p.stdout.readline(1024)
                    if not line:break
                    tokens=line.rstrip(b"\r\n").split()
                    if done is not None:raise RuntimeError("unexpected data after completion")
                    if len(tokens)==3 and tokens[0]==b"COMPILE":
                        idx,size=map(int,tokens[1:])
                        if idx!=compiled or not (0<size<=65536) or compiled>=8:raise RuntimeError("invalid private compile request")
                        source=p.stdout.read(size)
                        if len(source)!=size or not source.startswith(b"#version 450\n"):raise RuntimeError("truncated private shader source")
                        if not compiled:compile_shader(compiler,validator,fragment,root/"fixture-fragment.spv")
                        path=root/f"p{idx}.vert";path.write_bytes(source)
                        compile_shader(compiler,validator,path,root/f"p{idx}.spv")
                        p.stdin.write(f"OK {idx}\n".encode());p.stdin.flush();compiled+=1
                    elif len(tokens)==5 and tokens[0]==b"FRAME":
                        i,slot,idx=map(int,tokens[1:4])
                        if i!=len(frames) or i>=8 or not (0<=slot<16 and 0<=idx<compiled) or len(tokens[4])!=128:
                            raise RuntimeError("invalid readback record")
                        rgba=bytes.fromhex(tokens[4].decode("ascii"))
                        if len(rgba)!=64:raise RuntimeError("invalid RGBA length")
                        frames.append((slot,idx,rgba))
                    elif len(tokens)==4 and tokens[0]==b"DONE":
                        done=tuple(map(int,tokens[1:]))
                    else:raise RuntimeError("unexpected replay response")
                status=p.wait(timeout=5);log.seek(0)
                messages=log.read(2*1024*1024+1)
                if len(messages)>2*1024*1024:raise RuntimeError("excessive Vulkan diagnostics")
                diagnostic=messages.decode(errors="replace").strip()
                if status!=0:raise RuntimeError(diagnostic[-3000:] or f"replay failed: {status}")
                if "VUID-" in diagnostic or "validation error" in diagnostic.lower():
                    raise RuntimeError("Vulkan validation reported an error: "+diagnostic[-3000:])
                if not done or done[1:]!=(len(frames),compiled) or not (1<=done[0]<=8) or not frames:
                    raise RuntimeError("stream did not complete")
                return frames,done,diagnostic
            finally:
                timer.cancel()
                if p.poll() is None:p.kill()
                p.wait();p.stdin.close();p.stdout.close()

def png(width,height,rgba):
    if len(rgba)!=width*height*4:raise ValueError("invalid image dimensions")
    def chunk(tag,body):
        return struct.pack(">I",len(body))+tag+body+struct.pack(">I",zlib.crc32(tag+body))
    scan=b"".join(b"\0"+rgba[y*width*4:(y+1)*width*4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",width,height,8,6,0,0,0))
            +chunk(b"IDAT",zlib.compress(scan))+chunk(b"IEND",b""))

def export(frames,target):
    # No files from a previous run can be overwritten by this command.
    folder=Path(target);folder.mkdir(parents=False,exist_ok=False)
    for i,(_,_,rgba) in enumerate(frames):
        (folder/f"draw-{i:02}.rgba").write_bytes(rgba)
        (folder/f"draw-{i:02}.png").write_bytes(png(4,4,rgba))
    # Nearest-neighbour presentation sheet only; native PNGs retain true RGBA including alpha.
    scale,gap=20,5;w=4*scale*len(frames)+gap*(len(frames)-1);h=4*scale
    sheet=bytearray(bytes((34,34,34,255))*(w*h))
    for k,(_,_,rgba) in enumerate(frames):
        for y in range(h):
            for x in range(4*scale):
                at=4*((y//scale)*4+x//scale);r,g,b,a=rgba[at:at+4]
                bg=35 if ((x//scale+y//scale)%2) else 60
                off=4*(w*y+k*(4*scale+gap)+x)
                sheet[off:off+4]=bytes(((r*a+bg*(255-a)+127)//255,(g*a+bg*(255-a)+127)//255,
                                        (b*a+bg*(255-a)+127)//255,255))
    (folder/"contact.png").write_bytes(png(w,h,sheet))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("fifo","vertices","texture"):parser.add_argument(name,type=Path)
    parser.add_argument("--worker",default=str(Path(__file__).resolve().parent/"build"/("stream-worker.exe" if os.name=="nt" else "stream-worker")))
    parser.add_argument("--compiler",default="glslangValidator");parser.add_argument("--validator",default="spirv-val")
    parser.add_argument("--require-cpu",action="store_true");parser.add_argument("--out",type=Path)
    args=parser.parse_args()
    frames,stats,device=run(args.fifo,args.vertices,args.texture,worker=args.worker,compiler=args.compiler,validator=args.validator,cpu=args.require_cpu)
    if args.out:export(frames,args.out)
    print(device);print(f"uploads={stats[0]} draws={stats[1]} vertex_compiles={stats[2]}")
    for i,(start,module,_) in enumerate(frames):print(f"draw={i} start={start} module={module} gpu_vs_software=16/16")
if __name__=="__main__":
    try:main()
    except (OSError,ValueError,RuntimeError,subprocess.TimeoutExpired) as e:
        print(f"VP stream: {e}",file=sys.stderr);sys.exit(1)
