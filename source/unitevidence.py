"""Per-unit evidence for the current verified browser build, with probe errors intact."""

import argparse
from collections import defaultdict
import csv
import json
from pathlib import Path
import tempfile

from callledger import ledger


def export(root, target):
    def rows(name):
        with (root/name).open(newline="") as f:
            return list(csv.DictReader(f))
    # Recheck the module identity and every function even when a CSV from
    # a previous release still exists in the build folder.
    with tempfile.TemporaryDirectory() as tmp:
        regenerated=Path(tmp,"calls.csv")
        stats=ledger(root,regenerated)
        if regenerated.read_bytes()!=(root/"call-ledger.csv").read_bytes():
            raise ValueError("Regenerate call-ledger.csv for the current module")
    source=rows("units.csv")
    probes=json.loads((root/"unit-results.json").read_text())
    by_file={row["file"]:row for row in probes}
    assert len(by_file)==len(probes)==len(source)
    assert set(by_file)=={row["file"] for row in source}
    data=json.loads((root/"browser-results.json").read_text())
    steps={r[0] for r in data["tests"] if r and isinstance(r[0],str)}
    # These units use boot state, interactive dimensions, or compile-time
    # statements. Retain the separate live evidence even when the static
    # include test suppresses the required side effects.
    sessions={
        "StartOS.HC":("mounted StartOS, Cd and Once.HC","live startup"),
        "Demo/Games/TreeCheckers.HC":("Serial loopback, interactive TreeCheckers definitions and persistent strokes","interactive game"),
        "Demo/Directives.HC":('#include "::/Demo/Directives";',"prompt include"),
        "Kernel/Kernel.PRJ":("Linked series and mounted task check","project and task identity"),
        "Compiler/Compiler.PRJ":("Mounted Compiler.PRJ","project, recursive compilation and call"),
    }
    procedures=defaultdict(list)
    for row in rows("call-ledger.csv"):
        procedures[row["file"]].append(row)
    unresolved=defaultdict(int)
    for row in rows("functions.csv"):
        if row["kind"]=="asm binding" and row["status"]=="requires port":
            unresolved[row["file"]]+=1
    fields=["file","module_sha256","holyc_bodies","asm_bindings","asm_pending",
            "partial_or_better","aot_linked","linked_body_returned","mounted_jit_entry_traced",
            "linked_return_or_jit_entry","probe_wasm_bytes","probe_edits","probe_diagnostic",
            "specific_chromium_check","linked_or_mounted_test_suites",
            "adapted_mounted_entry","adapted_mounted_suites",
            "context_wasm_bytes","context_helper_calls","context_input"]
    total=0
    with target.open("w",newline="") as f:
        writer=csv.DictWriter(f,fieldnames=fields)
        writer.writeheader()
        for unit in source:
            name=unit["file"]
            calls=procedures[name]
            assert len(calls)==int(unit["bodies"]),name
            probe=by_file[name]
            row=dict(file=name,module_sha256=data["module_sha256"],holyc_bodies=len(calls),
                     asm_bindings=unit["asm_bindings"],asm_pending=unresolved[name],
                     probe_wasm_bytes=probe["bytes"],probe_edits=" | ".join(probe["source_edits"]),
                     probe_diagnostic=probe.get("error",""))
            context=probe.get("context",{})
            if context:
                assert not probe["bytes"] and context["bytes"]>0 and context["inner"]>0
                row.update(context_wasm_bytes=context["bytes"],
                           context_helper_calls=context["inner"],
                           context_input=context.get("input",""))
            suites=set()
            for field in fields[5:10]:
                row[field]=sum(int(p[field]) for p in calls)
            row["adapted_mounted_entry"]=sum(int(p["adapted_mounted_entry"]) for p in calls)
            row["adapted_mounted_suites"]=" | ".join(sorted({
                t for p in calls for t in p["adapted_mounted_suites"].split(" | ") if t
            }))
            total+=row["linked_return_or_jit_entry"]
            for p in calls:
                for key in ("linked_body_return_suites","mounted_jit_suites"):
                    suites.update(x for x in p[key].split(" | ") if x)
            row["linked_or_mounted_test_suites"]=" | ".join(sorted(suites))
            if name in sessions:
                marker,scope=sessions[name]
                if marker in steps:
                    row["specific_chromium_check"]=scope
            writer.writerow(row)
    assert total==stats["body_or_jit"]
    print(len(source),"source units reconciled with",total,"observed procedure identities")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package",nargs="?",type=Path,default=Path("."))
    parser.add_argument("--out",type=Path,default=Path("unit-evidence.csv"))
    args=parser.parse_args()
    export(args.package,args.out)
