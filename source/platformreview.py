"""Distinguish browser implementations from the V5.03 PC operations.
Retain the ISO body identities even for functions wholly retargeted to
a different ABI. Linkage and evidence of execution are tracked separately.
"""
import csv
from pathlib import Path


def decisions():
    return [
        ('Compiler/BackLib.HC', 22, 'ICRex', 'Emit a REX byte', 'groupemitcheck.cjs', 'Optional high group of a Wasm local number, or signed operand extension.'),
        ('Compiler/BackLib.HC', 28, 'ICOpSizeRex', 'Choose operand-size and REX prefixes', 'backendunitcheck.cjs', 'Emit i32.wrap_i64 and an optional signed or unsigned extension.'),
        ('Kernel/KInts.HC', 129, 'IntsInit', 'Program the interrupt controllers', 'kernelbootcheck.cjs', 'Enable the browser clock after timer setup. There is no external interrupt controller.'),
        ('Kernel/KInts.HC', 143, 'IntNop', 'Acknowledge a physical interrupt', 'kernelbootcheck.cjs', 'Acknowledge early timer deliveries to the default handler before installation of the live jiffy counter.'),
        ('Kernel/KMisc.HC', 1, 'PortNop', 'Read an interrupt mask for bus timing', 'miscunitcheck.cjs', 'Sample the browser clock for one microsecond with a cooperative wait if clock resolution is too low.'),
        ('Kernel/Mem/PageTables.HC', 199, 'MemPageTable', 'Return a physical page table entry', 'spanquerycheck.cjs', 'Return read-only object access flags in WebAssembly linear memory. No physical frame numbers or writable page entries.'),
        ('Kernel/MultiProc.HC', 71, 'TSSBusy', 'Set the busy bit of a hardware task descriptor', 'sethstackcheck.cjs', 'Control whether a cooperative CPU can accept a job. No hardware descriptor.'),
        ('Kernel/MultiProc.HC', 76, 'TSSNew', 'Build a hardware task state segment', 'sethstackcheck.cjs', 'Allocate a guest CTSS with a bounded stack of active Wasm job handles.'),
        ('Kernel/MultiProc.HC', 149, 'MPIntAll', 'Broadcast to other processors', 'sethmpcheck.cjs', 'Send valid software events to other active cooperative CPUs.'),
        ('Kernel/MultiProc.HC', 159, 'MPNMInt', 'Send a nonmaskable interprocessor interrupt', 'sethmpcheck.cjs', 'Stop the other cooperative worker queue.'),
        ('Kernel/MultiProc.HC', 164, 'MPHalt', 'Halt secondary processors', 'sethmpcheck.cjs', 'Retire the secondary queue, including pending work and task resources.'),
        ('Kernel/MultiProc.HC', 171, 'MPAPICInit', 'Program a local interrupt controller', 'sethstackcheck.cjs', "Install the current CCPU's software wake handler."),
        ('Kernel/MultiProc.HC', 283, 'Core0StartMP', 'Start physical secondary processors', 'sethmpcheck.cjs', 'Opt in to one secondary Seth queue when a worker slot is free. Scheduling remains cooperative.'),
    ]


def report(defs, tracked):
    index = {(d["file"], d["line"], d["name"]): d for d in defs}
    with Path("functions.csv").open(newline="") as f:
        hashes = {(d["file"], int(d["line"]), d["name"]): d["body_sha256"]
                  for d in csv.DictReader(f) if d["kind"] == "HolyC"}
    reviewed = set()
    rows = []
    for file, line, name, reason, suite, behavior in decisions():
        key = (file, line, name)
        assert key in index and key not in reviewed, key
        assert Path(suite).is_file() and len(hashes[key]) == 64, key
        linked=bool(index[key].get("linked"))
        assert linked == (f"{file}:{line}:{name}" in tracked), key
        reviewed.add(key)
        rows.append([*key, hashes[key], "retargeted" if linked else "excluded", reason, suite, behavior])
    columns=["file", "line", "name", "body_sha256", "source_status",
             "original_operation", "related_test", "browser_behavior"]
    excluded=[r for r in rows if r[4]=="excluded"]
    for path,items in [("platform-boundaries.csv",excluded),("target-adaptations.csv",rows)]:
        with Path(path).open("w", newline="") as f:
            out=csv.writer(f)
            out.writerow(columns)
            out.writerows(items)
    print(f"Reviewed {len(rows)} platform adaptations, {len(excluded)} excluded from source coverage")
