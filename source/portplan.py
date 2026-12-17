"""Rank dependency gaps without executing the ISO. Use source identities, not bare names."""

import csv
import hashlib
import json
from collections import defaultdict
from pathlib import Path


def load(name):
    return json.loads(Path(name + ".json").read_text())


def write(name, data):
    Path(name + ".json").write_text(json.dumps(data, indent=2) + "\n")


def key(row):
    return f"{row['file']}:{row['line']}:{row['name']}"


def leaves(defs, start):
    """Traverse emitted dependencies, retaining cycles until every edge is visited."""
    pending = [start]
    visited, missing = set(), set()
    while pending:
        index = pending.pop()
        if index in visited:
            continue
        visited.add(index)
        row = defs[index]
        if row.get("linked"):
            continue
        if "index" not in row:
            missing.add(index)
        else:
            pending.extend(row["dependencies"])
    return missing


def rank(defs):
    users, single = defaultdict(list), defaultdict(list)
    for i, body in enumerate(defs):
        if body["id"] != i:
            raise ValueError("Source inventory and linker IDs disagree")
        if body.get("linked") is not False:
            continue
        gaps = leaves(defs, i)
        if not gaps:
            raise ValueError("No missing dependency for " + key(body))
        for gap in gaps:
            users[gap].append(key(body))
            if len(gaps) == 1:
                single[gap].append(key(body))
    rows = []
    for gap in users:
        src = defs[gap]
        reason = src.get("error", "")
        excluded = reason in ("platform-specific body excluded", "assembly excluded")
        rows.append(
            dict(
                source=key(src),
                route="platform boundary" if excluded else "source review",
                only_gap=len(single[gap]),
                total_affected=len(users[gap]),
                diagnostic=reason,
                sole_dependents=" | ".join(sorted(single[gap])),
                all_dependents=" | ".join(sorted(users[gap])),
            )
        )
    return sorted(
        rows,
        key=lambda r: (
            r["route"] == "platform boundary",
            -r["only_gap"],
            -r["total_affected"],
            r["source"],
        ),
    )


def compare(field, current):
    before = set(load("baseline")[field])
    return dict(
        before=len(before),
        now=len(current),
        gained=sorted(current - before),
        lost=sorted(before - current),
    )


def regressions(report):
    return {
        k: v["lost"] for k, v in report.items() if isinstance(v, dict) and v.get("lost")
    }


def audit_plan():
    defs = load("aot-results")
    rows = rank(defs)
    with open("blockers.csv", "w", newline="") as f:
        out = csv.DictWriter(
            f,
            fieldnames=[
                "source",
                "route",
                "only_gap",
                "total_affected",
                "diagnostic",
                "sole_dependents",
                "all_dependents",
            ],
        )
        out.writeheader()
        out.writerows(rows)
    linked = {key(d) for d in defs if d.get("linked")}
    units = {row["file"] for row in load("unit-results") if row["bytes"] > 0}
    tracked = {"source adaptation", "JIT demo", "JIT startup", "AOT linked"}
    with open("functions.csv", newline="") as f:
        current = {key(row) for row in csv.DictReader(f) if row["status"] in tracked}
    import groupgaps
    groupgaps.report(defs,current)
    import platformreview
    platformreview.report(defs, current)
    prior = {
        name for name, status in load("guestcompiler-stage").items() if status in tracked
    }
    if (
        len(current)
        != load("audit-results")["functions_with_at_least_partial_source_work"]
    ):
        raise ValueError("Ledger and audit disagree")
    groupgaps.rechecks(defs,current,prior,load("unit-results"))
    delta = dict(
        before=len(prior),
        now=len(current),
        gained=sorted(current - prior),
        lost=sorted(prior - current),
    )
    report = dict(
        baseline=load("baseline")["title"],
        linked=compare("linked", linked),
        units=compare("units", units),
        tracked=delta,
        note="Only gap means the sole missing source dependency of an already emitted body. Counts overlap across shared paths and are not verified runtime behavior.",
    )
    write("audit-diff", report)
    print(
        "Dependency groups:",
        len(rows),
        "• linked:",
        len(linked),
        "• units:",
        len(units),
        "• source coverage:",
        len(current),
    )
    if regressions(report):
        raise SystemExit("Regression since baseline: " + str(regressions(report)))


def execution_plan(traces, body_calls):
    defs = load("aot-results")
    digest = hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest()
    browser = load("browser-results")
    if browser["module_sha256"] != digest or browser["errors"]:
        raise ValueError("Browser evidence missing or stale")
    callers = defaultdict(set)
    traces["Chromium"] = browser["aot_returned"]
    for suite, ids in traces.items():
        for i in ids:
            if i < 0 or i >= len(defs) or not defs[i].get("linked"):
                raise ValueError(f"Unknown static call {suite} {i}")
            callers[key(defs[i])].add(suite)
    bodies = defaultdict(set)
    body_calls["Chromium"] = browser["aot_body_returns"]
    for suite, ids in body_calls.items():
        for i in ids:
            if type(i) is not int or i < 0 or i >= len(defs) or not defs[i].get("linked"):
                raise ValueError(f"Unknown linked return {suite} {i}")
            bodies[key(defs[i])].add(suite)
    if not body_calls["Chromium"] or not any(suites - {"Chromium"} for suites in bodies.values()):
        raise ValueError("Missing independent linked body evidence")
    asserted = {key(row) for row in load("aot-executed")}
    if asserted - set(callers):
        raise ValueError(
            "Explicit AOT checks missing from trace: " + str(asserted - set(callers))
        )
    linked = {key(d) for d in defs if d.get("linked")}
    report = dict(
        module_sha256=digest,
        linked=len(linked),
        observed=len(callers),
        observed_change=compare("observed", set(callers)),
        explicitly_checked=compare("asserted", asserted),
        browser_observed=len(traces["Chromium"]),
        note="Observed service requests include guards and fast paths. Body returns count indirect table calls that actually returned to the dispatcher, including cooperative yields. Neither proves complete behavior.",
        body_returns=len(bodies),
        body_returned_in={s: sorted(v) for s,v in sorted(bodies.items())},
        body_without_direct_request=sorted(set(bodies)-set(callers)),
        request_without_body_return=sorted(set(callers)-set(bodies)),
        observed_in={s: sorted(v) for s, v in sorted(callers.items())},
        unobserved=sorted(linked - set(callers)),
    )
    write("execution-evidence", report)
    print(f"Observed returns from {len(bodies)} distinct linked Wasm bodies")
    if regressions(report):
        raise SystemExit("AOT test coverage regressed: " + str(regressions(report)))
    print(
        f"Observed direct calls to {len(callers)} distinct AOT functions, {len(asserted)} with targeted checks."
    )


if __name__ == "__main__":
    audit_plan()
