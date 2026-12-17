"""Independently check a projectvisit.cjs trace against V5.03 media."""
from pathlib import Path
import hashlib, json, os, re, runpy, sys, tempfile

root=Path.cwd()
trace=json.loads(Path(sys.argv[1] if len(sys.argv)>1 else "visit.json").read_text())
if not trace["complete"]:
    raise ValueError("incomplete project visit")
with tempfile.TemporaryDirectory() as work:
    try:
        os.chdir(work)
        Path("TempleOS.ISO").symlink_to(root/"TempleOS.ISO")
        runpy.run_path(str(root/"extract.py"))
        def file(path):
            raw=Path("T"+path.removesuffix(".Z")).read_bytes()
            return dict(path="T:"+path,bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest())
        project="/Compiler/Compiler.PRJ"
        manifest=[file(project)]
        for child in re.findall(r'^#include "([^"]+)"',Path("T"+project).read_text("latin1"),re.M):
            manifest.append(file(child if child.startswith("/") else "/Compiler/"+child+".HC.Z"))
    finally:
        os.chdir(root)

if len(manifest)!=len(trace["includes"]):
    raise ValueError("different project length")
for source,observed in zip(manifest,trace["includes"]):
    if any(observed[key]!=value for key,value in source.items()):
        raise ValueError("unexpected input at "+source["path"])
digest=hashlib.sha256(json.dumps(manifest,separators=(",",":")).encode()).hexdigest()
if digest!=trace["manifest"]:
    raise ValueError("manifest digest mismatch")
print("PASS",len(manifest),"guest buffers and traversal order match V5.03",digest)
