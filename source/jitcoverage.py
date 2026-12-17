"""Record source functions entered in real #include runs, excluding edited files."""

from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
import subprocess
import tempfile
from pathlib import Path


def checksum(data):
    h = 14695981039346656037
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return f"{h:x}"


def collect(native, adapted=False):
    runs = {}
    hashes = {}
    # Each test starts the built OS, mounts the actual volume, types the
    # include and checks observable results. Exit failures invalidate the run.
    with tempfile.TemporaryDirectory() as folder:
        tests = (
            # PrsUnaryTerm can run from a later include even after CExts
            # has been lowered. Verify the original unit fingerprint just
            # as for the other mounted bodies. Edited backend files do
            # not contribute their procedure identities to this count.
            "forwardwaitcheck",
            "compilermaincheck",
            "diskunitcheck",
            "miscunitcheck",
            "backendunitcheck",
            "frontendunitcheck",
            "headerstreamcheck",
            "graphicsinitunitcheck",
            "graphicstextcheck",
            "graphicsrawhidecheck",
            "graphicswintercheck",
            "graphicslayercheck",
            "varoomcheck",
            "arithmeticcheck",
            "registrycheck",
            "latedefinescheck",
            "largeunitcheck",
            "dynamicunitcheck",
            "graphicsracecheck",
            "graphicswatercheck",
            "argtypecheck",
            "graphicsappscheck",
            "graphicsodecheck",
            "workercheck",
            "reportcheck",
            "graphicslightcheck",
            "graphicspickcheck",
            "graphicstransformcheck",
            "graphicspolecheck",
            "dolcallbackcheck",
            "portablecheck",
            "processorcheck",
            "screenhookscheck",
            "filemgrcheck",
            "reportfieldscheck",
            "mountedmathcheck",
            "grmathunitcheck",
            "wordsearchcheck",
            "sethmpcheck",
            "spritetextcheck",
            "budgetcheck",
            # The same programs also run without probe calls in ./verify.
            # The offset test is intentionally run only without probes, since
            # injected service calls would change the byte positions it checks.
            "adamentrycheck",
            "archivecheck",
            "baregraphicscheck",
            "callbackcheck",
            "canvascheck",
            "classcapacitycheck",
            "consolecheck",
            "continuationcheck",
            "datascopecheck",
            "digitscheck",
            "docguestcheck",
            "drawinglinkscheck",
            "formcheck",
            "frontunitcheck",
            "graphicscheck",
            "graphicseventscheck",
            "includewindowcheck",
            "initrecordcheck",
            "liveconstantcheck",
            "mathunitcheck",
            "mouseframecheck",
            "ostestcheck",
            "pantextcheck",
            "psalmodycheck",
            "pulldowncheck",
            "recursioncheck",
            "startupunitscheck",
            "staticcheck",
            "viewlayoutcheck",
            "waitcheck",
            "warmbootcheck",
        )
        if adapted:
            # Independent pass for mounted target-specific code. File
            # identity is necessary here but cannot certify body equality.
            tests = (
                "accountunitcheck", "bootstartcheck", "faultunitcheck",
                "adamreplaycheck", "adamentrycheck",
                "diskunitcheck", "taskunitcheck", "poolunitcheck", "spanquerycheck",
                "compilermaincheck", "frontunitcheck", "deferredqueuecheck",
                "criticalsectioncheck", "workerjobscheck", "headerstreamcheck",
                "batchdrivecheck", "memunitcheck", "stringunitcheck",
                "displayunitcheck", "archiveunitcheck", "projectcheck",
            )
        assert len(tests)==len(set(tests))

        def instrument(name):
            path = Path(folder, name + ".json")
            test = name + ".cjs"
            proc = subprocess.run(
                ["node", "--require", "./jittrace.cjs", test],
                env=dict(os.environ, TEMPLE_JIT_TRACE=str(path),
                         TEMPLE_TRACE_KIND="adapted" if adapted else "source"),
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                # OSTestSuite runs 67 demos and 16 reports in a single
                # instrumented process. Allow time on a shared machine.
                timeout=600 if name=="ostestcheck" else 120,
            )
            if proc.returncode:
                raise RuntimeError(
                    test + "\n" + proc.stdout.decode("utf8", "replace")[-1800:]
                )
            entries = json.loads(path.read_text())
            if not entries:
                raise RuntimeError(test + ": no included function entry reached")
            return test, entries

        # Each test has a fresh memory and independent trace file. Merge in
        # declaration order so the per-function suite lists are reproducible.
        with ThreadPoolExecutor(max_workers=2) as pool:
            results=list(pool.map(instrument,tests))
        for test, entries in results:
            for i, probe, size in entries:
                original = native[i]
                file = original["file"]
                if file not in hashes:
                    data = Path("T", file).read_bytes()
                    hashes[file] = (
                        len(data),
                        checksum(data),
                        hashlib.sha256(data).hexdigest(),
                    )
                n, hash64, sha = hashes[file]
                if (size, probe) != (n, hash64):
                    if adapted:
                        raise ValueError("Changed source incorrectly received adapter: "+file)
                    continue
                d = runs.setdefault(
                    i,
                    dict(
                        id=i,
                        file=file,
                        line=original["line"],
                        name=original["name"],
                        source_sha256=sha,
                        tests=[],
                    ),
                )
                if test not in d["tests"]:
                    d["tests"].append(test)
    if adapted:
        summary = dict(module_sha256=hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest(),
                       entries=[runs[i] for i in sorted(runs)])
        Path("jit-adapted.json").write_text(json.dumps(summary,indent=1)+"\n")
        print("Observed",len(runs),"procedure names in adapted mounted files")
        return runs
    Path("jit-executed.json").write_text(
        json.dumps([runs[i] for i in sorted(runs)], indent=1) + "\n"
    )
    print(
        "Observed entries to",
        len(runs),
        "distinct ISO functions compiled from mounted files",
    )
    return runs
