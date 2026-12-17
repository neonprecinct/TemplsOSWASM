"""Run in an unpacked release. Recreate the ISO-derived inputs without Zig."""
import hashlib, json, re, shutil, subprocess, sys, tempfile
from pathlib import Path

def digest(data):
    return hashlib.sha256(data).hexdigest()

def require(test, label):
    if not test:
        raise ValueError(label)

# Generate in a fresh directory. No T tree, .inc output or cached compiler
# is copied in. Stop before Zig and static linking in the package build.
def regenerate(tmp):
    for p in [*Path().glob("*.py"), *Path().glob("*.h"), Path("TempleOS.ISO")]:
        shutil.copyfile(p, tmp / p.name)
    src = Path("build.py").read_text()
    pre, cut, post = src.partition('with TemporaryDirectory(prefix=".link-"')
    require(cut and "sysimage.link(" in post and "kernelproject.emit(" in pre, "build stages")
    (tmp/"prepare_inputs.py").write_text(pre + """
import json, hashlib
Path('rebuilt.dat').write_bytes(volume)
Path('sources.json').write_text(json.dumps([
    [d['id'],d['file'],d['line'],d['name'],hashlib.sha256(d['body'].encode('latin1')).hexdigest()]
    for d in native_inputs if d.get('body')]))
""")
    subprocess.run([sys.executable, "-B", "prepare_inputs.py"], cwd=tmp, check=True)
    generated = sorted(tmp.glob("*.inc"))
    for f in generated + [tmp/"volume.csv"]:
        require(f.read_bytes()==Path(f.name).read_bytes(), f.name)
    require((tmp/"rebuilt.dat").read_bytes()==Path("volume.dat").read_bytes(), "volume.dat")
    fresh = json.loads((tmp/"sources.json").read_text())
    print("PASS regenerated",len(generated),"includes and RedSea volume from ISO")
    return fresh

def headers():
    seen, todo = set(), ["port.c"]
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        seen.add(name)
        todo.extend(re.findall(r'^\s*#\s*include\s*"([^"]+)"',Path(name).read_text("latin1"),re.M))
    print("PASS resolved",len(seen)-1,"local C includes")
    return seen

def source_guards(tmp, seen):
    # Inspect decoded source bytes independently of the Python generators.
    def decode(s):
        return re.sub(rb"\\([0-7]{3})",lambda m:bytes([int(m[1],8)]),s)
    projects={}
    for kind in ("compiler","kernel"):
        manifest=kind+"project.inc"
        if kind=="kernel" and manifest not in seen and "kernelfresh.inc" not in seen:
            continue
        require({manifest,kind+"fresh.inc"} <= seen,kind+" project include pair")
        units={}
        for row in Path(manifest).read_bytes().splitlines():
            name,src,size=re.fullmatch(rb'\{"T:/([^"]+)","([^"]*)",(\d+)\},',row).groups()
            src=decode(src)
            require(name not in units and len(src)==int(size),name)
            require(src==(tmp/"T"/name.decode("ascii")).read_bytes(),name)
            units[name]=src
        bodies=Path(kind+"fresh.inc").read_bytes().splitlines()
        require(len(bodies)==(269 if kind=="compiler" else 603),kind+" body count")
        print("PASS",manifest,len(units),"ISO files and",len(bodies),"generated definitions")
        projects.update(units)
    matched=0
    for row in Path("criticalsource.inc").read_bytes().splitlines():
        fields=re.findall(rb'"([^"]*)"',row)
        if len(fields)<3 or fields[0][3:] not in projects:
            continue
        name=fields[0][3:]
        require(decode(fields[2])==projects[name],name)
        matched+=1
    require(matched>=15,"source adaptation guards")
    print("PASS",matched,"adaptation guards match ISO project bytes")

def adapted(module):
    def decode(s):
        return re.sub(rb"\\([0-7]{3})",lambda m:bytes([int(m[1],8)]),s)
    manifest=Path("criticalsource.inc").read_bytes()
    for name,marker in ((b"BackA",b"ICU8(tmpi,0x7E);"),
                        (b"Lex",b"PortLexSource(cc,"),
                        (b"PrsLib",b"PortWasmGroup(cc,"),
                        (b"CMain",b"PortWasmJoin(cc,")):
        prefix=b'{"T:/Compiler/'+name+b'.HC",'
        row,=[s for s in manifest.splitlines() if s.startswith(prefix)]
        fields=re.findall(rb'"([^"]*)"',row)
        target=decode(fields[-1])
        require(marker in target and target in module,name)
    print("PASS saved lexer, parser, ICMul and module join source in linked image")

def linked(data, entries):
    # Parse lengths independently of the linker. Static calls and $$
    # addresses have already been relocated in the final body digests.
    pos=8
    def number():
        nonlocal pos
        value=0
        for shift in range(0,35,7):
            b=data[pos]; pos+=1
            value|=(b&127)<<shift
            if b<128:
                return value
        raise ValueError("invalid LEB128")
    check="""const m=new WebAssembly.Module(require('fs').readFileSync('temple.wasm'));
const ex=WebAssembly.Module.exports(m).map(x=>x.name);
if(ex.includes('aotBuild')||ex.includes('aotInfo')||!ex.includes('kernelSlots'))throw Error('link exports');
console.log(WebAssembly.Module.imports(m).filter(x=>x.kind==='function').length)"""
    first=int(subprocess.check_output(["node","-e",check]))
    by_index={d["index"]:d for d in entries}
    require(len(by_index)==len(entries),"duplicate linked index")
    while pos<len(data):
        section=data[pos]; pos+=1
        size=number(); end=pos+size
        if section==10:
            for idx in range(first, first+number()):
                n=number()
                if idx in by_index:
                    d=by_index.pop(idx)
                    require(n==d["bytes"] and digest(data[pos:pos+n])==d["body_sha256"], d["name"])
                pos+=n
            require(pos==end,"code section")
        pos=end
    require(not by_index,"unmatched linked functions")
    print("PASS",len(entries),"linked Wasm body hashes and final exports")

if __name__=="__main__":
    require(digest(Path("TempleOS.ISO").read_bytes())==
            "5d0fc944e5d89c155c0fc17c148646715bc1db6fa5750c0b913772cfec19ba26","V5.03 ISO")
    for file in ("build","link.cjs","listpack.cjs","selectorcheck.js","projectselector.cjs"):
        require(Path(file).stat().st_size,file)
    seen=headers()
    with tempfile.TemporaryDirectory() as tmp:
        fresh=regenerate(Path(tmp))
        source_guards(Path(tmp),seen)
        print("Hand-maintained include files",sorted(n for n in seen if n.endswith(".inc") and not (Path(tmp)/n).exists()))
    entries=json.loads(Path("aot-results.json").read_text())
    require(fresh==[[d["id"],d["file"],d["line"],d["name"],d["input_sha256"]] for d in entries],"linker inputs")
    require(all(d["linked"] for d in entries),"unlinked body")
    require(sum(d["file"].startswith("Compiler/") for d in entries)==269,"compiler procedures")
    data=Path("temple.wasm").read_bytes()
    adapted(data)
    linked(data,entries)
