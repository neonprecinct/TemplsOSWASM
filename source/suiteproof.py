"""Run or verify the nine Part 12 checks from the distribution directory."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

CASES={
    "tour":"tourcheck.cjs",
    "last":"tourlastcheck.cjs",
    "nested":"ostestcheck.cjs",
    "home":"ostestcheck.cjs --file-guard",
    "bible":"ostestcheck.cjs --missing-bible",
    "numbered":"ostestcheck.cjs --numbered",
    "cancel":"tourcancelcheck.cjs",
    "editor":"toureditorcheck.cjs",
    "abort":"toureditorcheck.cjs --cancel",
}
INPUTS=["temple.wasm","volume.dat","tourplay.json","ostestplan.json","T/Misc/OSTestSuite.HC",
        "tourplay.inc","ostests.inc","screen.inc","T/Misc/Bible.TXT",
        *sorted({s.split()[0] for s in CASES.values()})]

def digest(path):
    h=hashlib.sha256()
    with open(path,"rb") as src:
        for data in iter(lambda:src.read(1<<20),b""):
            h.update(data)
    return h.hexdigest()

def inputs():
    return {p:digest(p) for p in INPUTS}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--run",type=Path,help="create a new directory and run each check in a fresh Node process")
    mode.add_argument("--collect",type=Path,help="validate existing logs and record their hashes against the current build")
    mode.add_argument("--verify",type=Path,help="compare a previously recorded directory with the current build")
    p.add_argument("--browser",type=Path,action="append",default=[],help="optional suitewatch JSON, repeatable")
    p.add_argument("--output",default="suite-coverage.csv")
    args=p.parse_args()
    root=args.run or args.collect or args.verify
    before=inputs()
    if args.run:
        root.mkdir(parents=True,exist_ok=False)
        for name,cmd in CASES.items():
            print("Running node",cmd,flush=True)
            with (root/(name+".log")).open("xb") as log:
                subprocess.run(["node",*cmd.split()],stdout=log,stderr=subprocess.STDOUT,check=True)
        if before!=inputs():
            raise ValueError("build inputs changed while running checks")
    index=root/"evidence.json"
    report=dict(inputs=before,commands=CASES,logs={n+".log":digest(root/(n+".log")) for n in CASES})
    if args.verify:
        saved=json.loads(index.read_text())
        if saved["origin"] not in {"run","collect"} or any(saved[k]!=v for k,v in report.items()):
            raise ValueError("saved build, command or log hash differs")
        origin=saved["origin"]
    else:
        origin="run" if args.run else "collect"
    cmd=[sys.executable,"suitecoverage.py","--strict","--output",args.output]
    for n in CASES:
        cmd.extend(["--"+n if n in {"tour","last"} else "--checks",root/(n+".log")])
    for path in args.browser:
        cmd.extend(["--browser",path])
    subprocess.run(cmd,check=True)
    if not args.verify:
        with index.open("x") as out:
            json.dump(dict(origin=origin,**report),out,indent=2)
            out.write("\n")
    print("PASS nine Node logs and current build hashes, origin",origin)

if __name__=="__main__":
    try:
        main()
    except (ValueError,KeyError,OSError,subprocess.CalledProcessError) as ex:
        raise SystemExit("FAIL "+str(ex)) from ex
