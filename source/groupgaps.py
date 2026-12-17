"""Cluster failures at their first uncompiled token across the entire ISO.

These are diagnostics, not credit. The per-function ledger determines coverage.
A shared token can have different causes, and a second error can surface after
the first fix. Keep full source identities for each affected definition.
"""

import csv
import re
from collections import defaultdict
from pathlib import Path
from survey import mask
from portplan import key, leaves


def clue(row, texts):
    file = row["file"]
    reason = row.get("error", "")
    if file.startswith("Compiler/Back"):
        return "replaced platform", "original x86 code generator"
    if reason in ("assembly excluded", "platform-specific body excluded"):
        return "replaced platform", file
    before = mask(row.get("before", "")).rstrip()
    found = re.search(r"([a-zA-Z_\x80-\xff][\w\x80-\xff]*)[\s)]*$", before)
    token = found[1] if found else ""
    if token and file.startswith(("Demo/", "Apps/")):
        if file not in texts:
            texts[file] = (
                Path("T", file).read_bytes().split(b"\0", 1)[0].decode("latin1")
            )
        src = texts[file]
        t = re.escape(token)
        if re.search(r"\bRegDft\([^\n]*\b" + t + r"\b", src):
            return "application data", "registry declarations"
        if re.search(r'\bDefinePrint\("' + t + '"', src):
            return "application data", "generated constants"
        if re.search(r"(?m)^#define\s+" + t + r"\s+[-+]?\d*\.\d+", src):
            return "application data", "floating point defines"
    if token and token not in ("return", "if", "else", "while", "for", "do"):
        return "near identifier", token
    return "inspect source", file


def groups(defs, tracked):
    failed = {d["id"] for d in defs if key(d) not in tracked}
    texts, direct, dependents = {}, defaultdict(set), defaultdict(set)
    for i in sorted(failed):
        row = defs[i]
        if row.get("linked"):
            raise ValueError("missing linked entry " + key(row))
        if "index" not in row:
            direct[clue(row, texts)].add(i)
        else:
            for leaf in leaves(defs, i):
                dependents[clue(defs[leaf], texts)].add(i)

    def entries(ids):
        return " | ".join(sorted(key(defs[i]) for i in ids))

    rows = []
    for route, clue_text in set(direct) | set(dependents):
        gap = route, clue_text
        bodies = direct[gap]
        parents = dependents[gap] - bodies
        rows.append(
            dict(
                category=route,
                clue=clue_text,
                direct=len(bodies),
                dependent=len(parents),
                files=" | ".join(sorted({defs[i]["file"] for i in bodies | parents})),
                bodies=entries(bodies),
                callers=entries(parents),
            )
        )
    assert set().union(*direct.values(), *dependents.values()) == failed
    return sorted(
        rows,
        key=lambda x: (
            x["category"] == "replaced platform",
            -x["direct"] - x["dependent"],
            -x["direct"],
            x["category"],
            x["clue"],
        ),
    )


def report(defs, tracked, path="source-groups.csv"):
    rows = groups(defs, tracked)
    with open(path, "w", newline="") as out:
        writer = csv.DictWriter(
            out,
            fieldnames=(
                "category",
                "clue",
                "direct",
                "dependent",
                "files",
                "bodies",
                "callers",
            ),
        )
        writer.writeheader()
        writer.writerows(rows)
    print(
        "Uncovered source groups:",
        len(rows),
        "across",
        len(defs) - len(tracked),
        "definitions",
    )


def rechecks(defs,tracked,prior,units,previous="guestcompiler-gaps.csv"):
    """Reconcile each previously blocked body with the new module.

    Crossing several groups is common for transitive callers. Report one
    line per body to prevent double counting, retaining all prior groups.
    """
    by_name={key(row):row for row in defs}
    tags=defaultdict(set)
    with open(previous,newline="") as f:
        for group in csv.DictReader(f):
            for col in ("bodies","callers"):
                for identity in group[col].split(" | "):
                    if identity:
                        tags[identity].add(group["category"]+" / "+group["clue"])
    if set(tags)!=set(by_name)-prior:
        raise ValueError("Group snapshot does not match the source ledger")
    gained=tracked-prior
    if not gained <= set(tags):
        raise ValueError("Unaccounted source change")
    modules={row["file"]:row for row in units}
    with open("rechecks.csv","w",newline="") as stream:
        out=csv.writer(stream)
        out.writerow(["source","prior_groups","new_source_work","linked","wasm_bytes","whole_file_probe","remaining_diagnostic"])
        for identity in sorted(tags):
            row=by_name[identity]
            module=modules.get(row["file"])
            if module is None:
                raise ValueError("Missing include probe for "+row["file"])
            out.writerow([identity," | ".join(sorted(tags[identity])),int(identity in gained),
                         int(bool(row.get("linked"))),row.get("bytes",0),module["bytes"],
                         row.get("error","" if row.get("linked") else "unresolved dependencies")])
    print("Rechecked",len(tags),"prior gaps across",len({by_name[s]["file"] for s in tags}),
          "files. New source entries:",len(gained))
