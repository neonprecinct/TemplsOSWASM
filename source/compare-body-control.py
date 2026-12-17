"""Compare bodycontrol.cjs stdout with the two browser driver reports.

From a built package with PYTHONPATH and PLAYWRIGHT_BROWSERS_PATH configured:
  node projectcycle.cjs project-node.json
  node bodycontrol.cjs > bodycontrol-node.log
  python3 bodycontrolbrowser.py chromium firefox
  python3 compare-body-control.py --output body-evidence.json

Use --check body-evidence.json to verify instead of writing the aggregate.
The --node, --chromium and --firefox options accept split control runs.
"""
import argparse
import copy
import hashlib
import json
import re
from pathlib import Path

TRAPS = ("PrsExpression", "OptPass789A", "ICU8", "AOTStoreCodeU8", "ICMul")
ORDER = (None, *TRAPS, "Add", "Writer")
NORMAL = "1d252dda63f1f4dc0d8eb564dc64cb9679ae587569082f7a2797097665984f47"
CHANGED = "298b64fbc6e0a604f7b05a9a50415b3fe03403eb0d4565415b5a253c3f469689"


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def read(path, node=False):
    text = path.read_text(encoding="utf-8").strip()
    if node and not text.startswith("["):
        # The CLI prints PASS summaries followed by one JSON array.
        header, sep, payload = text.partition("\n[")
        require(sep and all(line.startswith("PASS ") for line in header.splitlines()),
                f"{path} has unexpected output before its JSON array")
        text = "[" + payload
    return json.loads(text)


def collect(engine, paths):
    rows, version = [], None
    for path in paths:
        report = read(path, engine == "node")
        if engine != "node":
            require(report["version"] and version in (None, report["version"]),
                    f"{engine} version mismatch in {path}")
            version = report["version"]
            report = report["runs"]
        require(isinstance(report, list) and report, f"{path} has no runs")
        rows.extend(report)
    return rows if engine == "node" else {"version": version, "runs": rows}


def validate(engine, data, kernel, seed, rebuilt, seed_size):
    rows = data if engine == "node" else data["runs"]
    by_name = {row["target"]: row for row in rows}
    require(len(rows) == len(ORDER) and set(by_name) == set(ORDER),
            f"{engine} requires each of the eight controls exactly once")
    require(len({r["modified"] for r in rows}) == len(rows), f"{engine} repeated compiler image")
    require(len({by_name[n]["range"]["index"] for n in TRAPS}) == len(TRAPS),
            f"{engine} repeated trap body")
    for name in ORDER:
        r = by_name[name]
        label = f"{engine} {name or 'Baseline'}"
        require(r["moduleSha256"] == kernel and r["source"] == seed, f"{label} wrong kernel or seed")
        require(re.fullmatch("[0-9a-f]{64}", r["modified"]), f"{label} invalid digest")
        require((r["modified"] == seed) == (name is None), f"{label} unexpected mutation")
        counts = r["counters"]
        require(len(counts) == 5 and counts[:4] == [0]*4 and counts[4] >= 0,
                f"{label} bootstrap activity or bad counters")
        loc = r["range"]
        index, start, stop = (loc[k] for k in ("index", "start", "stop"))
        require(index >= 1 and 0 < start < stop <= seed_size, f"{label} invalid instruction range")
        if name in TRAPS:
            require(0 < r["changedBytes"] < stop-start and not r.get("inserted", 0),
                    f"{label} invalid body change")
            require(r["trap"] in ("unreachable", "unreachable executed"), f"{label} unexpected trap")
            require(r["site"] == f"wasm-function[{index}]:0x{start:x}", f"{label} trap offset mismatch")
            require("value" not in r and "rebuilt" not in r, f"{label} returned despite trap")
        else:
            require("trap" not in r and "site" not in r, f"{label} unexpected trap")
            if name is None:
                require(r["exports"] == 273 and r["rebuilt"] == rebuilt, f"{label} wrong project output")
                require(r["value"] == 42 and r["sha256"] == NORMAL and r["changedBytes"] == 0
                        and not r.get("inserted", 0), f"{label} wrong reference output")
            else:
                require(r["value"] == 13 and r["sha256"] == CHANGED and r["changedOutputOffset"] == 131,
                        f"{label} wrong altered output")
                require((r["changedBytes"], r.get("inserted", 0)) ==
                        ((1, 0) if name == "Add" else (2, 38)), f"{label} wrong mutation size")
                match = by_name["ICMul" if name == "Add" else "ICU8"]["range"]
                require(all(loc[k] == match[k] for k in ("index", "start", "stop")),
                        f"{label} changed a different function")
    return by_name


def original_format(merged):
    # The first seven tests were initially run separately from the writer
    # control. The combined driver adds two section offsets and inserted=0
    # to those tests. Retain the original evidence format when comparing
    # with that archive. Raw engine-to-engine comparison remains exact.
    old = copy.deepcopy(merged)
    for key, data in old.items():
        for row in (data if key == "node" else data["runs"]):
            if row["target"] != "Writer" and row.get("inserted") == 0:
                row.pop("inserted")
                row["range"].pop("bodyAt", None)
                row["range"].pop("sectionAt", None)
    return old


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--kernel", type=Path, default=Path("temple.wasm"))
    p.add_argument("--project", type=Path, default=Path("project-node.json"))
    for engine in ("node", "chromium", "firefox"):
        ext = "log" if engine == "node" else "json"
        p.add_argument("--"+engine, type=Path, nargs="+", default=[Path(f"bodycontrol-{engine}.{ext}")])
    group = p.add_mutually_exclusive_group()
    group.add_argument("--check", type=Path)
    group.add_argument("--output", type=Path)
    args = p.parse_args()
    kernel = hashlib.sha256(args.kernel.read_bytes()).hexdigest()
    project = read(args.project)
    require(project["moduleSha256"] == kernel and project["complete"] and project["repeatIdentical"]
            and project["originalSlots"] == 269 and project["counters"][:4] == [0]*4,
            "wrong or incomplete project-cycle report")
    first, second, third = project["generations"]
    require(all(g["exports"] == 273 for g in (first, second, third)) and
            second["sha256"] == third["sha256"] and second["bytes"] == third["bytes"],
            "inconsistent generation records")
    print("Kernel", kernel)
    print("Seed", first["sha256"])
    print("Rebuild", second["sha256"])
    merged = {}
    for engine in ("node", "chromium", "firefox"):
        data = collect(engine, getattr(args, engine))
        rows = validate(engine, data, kernel, first["sha256"], second["sha256"], first["bytes"])
        if engine == "node":
            reference = rows
        else:
            for name in ORDER:
                a, b = reference[name], rows[name]
                # The trap text is engine-specific and was checked separately.
                for key in (a.keys() | b.keys()) - {"trap"}:
                    require(key in a and key in b and a[key] == b[key],
                            f"{engine} {name or 'Baseline'} differs from Node in {key}")
        merged[engine] = data
        print("PASS", engine, "8 controls, five exact trap sites, reference 42, both mutations 13")
    if args.check:
        expected = read(args.check)
        if expected != merged:
            require(expected == original_format(merged), f"{args.check} differs from the raw reports")
            print("Matched original split-run schema after checking all new offsets across engines")
        print("PASS verified", args.check)
    if args.output:
        args.output.write_text(json.dumps(merged, indent=2)+"\n", encoding="utf-8")
        print("Wrote", args.output)
    print("PASS 24 controls matched the kernel, project and all three runtimes")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, TypeError, OSError) as error:
        raise SystemExit(f"FAIL {error}")
