"""Join V5.03 source identities with the evidence of a verified Wasm build."""
import argparse
import csv
import hashlib
import json
from pathlib import Path


def identity(row):
    return f"{row['file']}:{row['line']}:{row['name']}"


def ledger(root, target):
    def load(name):
        return json.loads((root / (name + ".json")).read_text())

    evidence = load("execution-evidence")
    browser = load("browser-results")
    audit = load("audit-results")
    digest = hashlib.sha256((root / "temple.wasm").read_bytes()).hexdigest()
    if digest != evidence["module_sha256"] or digest != browser["module_sha256"] or browser["errors"]:
        raise ValueError("Run verification against the current module before exporting evidence")
    functions = load("aot-results")
    with (root / "functions.csv").open(newline="") as src:
        original = {identity(row): row for row in csv.DictReader(src) if row["kind"] == "HolyC"}
    index = {identity(row): row for row in functions}
    assert len(index) == len(functions) == audit["holyc_bodies"]
    assert set(index) == set(original)
    assert sum(bool(f.get("linked")) for f in functions) == evidence["linked"]
    entries = load("jit-executed")
    for f in entries:
        assert identity(f) == identity(functions[f["id"]])
    jit = {identity(f): f["tests"] for f in entries}
    # Adapted procedures have their own column. An entry into a target
    # replacement must never count as execution of the original body.
    variants = load("jit-adapted")
    if digest != variants["module_sha256"]:
        raise ValueError("Adapted include audit belongs to a different build")
    with (root/"volume.csv").open(newline="") as src:
        manifest={r["path"].lstrip("/"):r["sha256"] for r in csv.DictReader(src)}
    ports={}
    for f in variants["entries"]:
        key=identity(f)
        if (key!=identity(functions[f["id"]]) or key in ports or
                f["source_sha256"]!=manifest[f["file"]] or not f["tests"]):
            raise ValueError("Unverified adapted include identity "+key)
        ports[key]=f["tests"]
    aot = evidence["observed_in"]
    targeted = {identity(f) for f in load("aot-executed")}
    assert set(jit) <= set(index)
    assert targeted <= set(aot) <= {k for k,v in index.items() if v.get("linked")}
    assert len(aot) == evidence["observed"]
    assert sorted(f["id"] for k,f in index.items() if "Chromium" in aot.get(k,[])) == sorted(set(browser["aot_returned"]))
    bodies = evidence["body_returned_in"]
    assert len(bodies)==evidence["body_returns"]
    assert set(bodies) <= {key for key,row in index.items() if row.get("linked")}
    assert sorted(index[key]["id"] for key, suites in bodies.items() if "Chromium" in suites)==sorted(set(browser["aot_body_returns"]))
    tested = set(jit) | set(aot)
    covered = {"AOT linked","JIT demo","JIT startup","source adaptation"}
    count = sum(f["status"] in covered for f in original.values())
    assert count == audit["functions_with_at_least_partial_source_work"]
    with target.open("w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(["file","line","name","source_status","partial_or_better","aot_linked",
                         "direct_aot_call_traced","mounted_jit_entry_traced","either_trace",
                         "explicit_aot_check","direct_aot_suites","mounted_jit_suites",
                         "source_body_sha256","linked_module_sha256","linked_body_returned",
                         "linked_body_return_suites","linked_return_or_jit_entry",
                         "adapted_mounted_entry","adapted_mounted_suites"])
        for key,row in original.items():
            writer.writerow([row["file"],row["line"],row["name"],row["status"],
                             int(row["status"] in covered),int(bool(index[key].get("linked"))),
                             int(key in aot),int(key in jit),int(key in tested),int(key in targeted),
                             " | ".join(aot.get(key,[]))," | ".join(jit.get(key,[])),
                             row["body_sha256"],digest,int(key in bodies),
                             " | ".join(bodies.get(key,[])),int(key in bodies or key in jit),
                             int(key in ports)," | ".join(ports.get(key,[]))])
    return dict(bodies=len(index), partial_or_better=count, linked=evidence["linked"],
                adapted_mounted_entries=len(ports),
                aot_direct=len(aot), jit_entry=len(jit), both=len(set(aot)&set(jit)),
                either=len(tested), explicit_aot_checks=len(targeted),
                body_returns=len(bodies), body_or_jit=len(set(bodies)|set(jit)),
                nested_only=len(set(bodies)-set(aot)), service_only=len(set(aot)-set(bodies)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package",nargs="?",type=Path,default=Path("."))
    parser.add_argument("--out",type=Path,default=Path("call-ledger.csv"))
    args=parser.parse_args()
    print(json.dumps(ledger(args.package,args.out),indent=2))
