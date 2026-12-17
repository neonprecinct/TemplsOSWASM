"""Run three independent sets of browser sessions and require all results."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json
import os
import subprocess
import sys


def run(phase, directory):
    report = Path(directory, phase + ".json")
    subprocess.run([sys.executable, "smoke.py", phase, str(report)], check=True)
    return json.loads(report.read_text())


def main():
    digest = hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest()
    phases = ("first", "second", "third")
    # Each starts with a fresh HTTP request at the same point as the
    # sequential suite's reload. Keep the order for reports and evidence.
    with TemporaryDirectory() as tmp, ThreadPoolExecutor(max_workers=len(phases)) as pool:
        jobs = [pool.submit(run, phase, tmp) for phase in phases]
        parts = [job.result() for job in jobs]
    combined = parts[-1].copy()
    for part in parts:
        assert part["browser"] == combined["browser"]
        assert part["module_sha256"] == digest
        assert part["tests"] and part["aot_returned"] and part["aot_body_returns"] and not part["errors"]
    for name in ("tests", "requests"):
        combined[name] = [item for part in parts for item in part[name]]
    combined["aot_returned"] = sorted({i for part in parts for i in part["aot_returned"]})
    combined["aot_body_returns"] = sorted({i for part in parts for i in part["aot_body_returns"]})
    combined["session_group_sizes"] = [len(part["tests"]) for part in parts]
    assert hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest() == digest
    Path("browser-results.json").write_text(json.dumps(combined, indent=2))
    print(
        "PASS Chromium",
        combined["browser"],
        len(combined["tests"]),
        "checks/operations",
    )


def serve():
    # Wait for our own server to bind the package root. If an explicitly
    # selected port is busy, do not run tests against the other listener.
    env = dict(os.environ, NO_OPEN="1", PORT=os.getenv("PORT", "0"))
    with subprocess.Popen(
        ["./start"],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        env=env,
    ) as server:
        try:
            url = server.stdout.readline().strip()
            if not url.startswith("http://127.0.0.1:"):
                raise RuntimeError(
                    "Could not start the package server on PORT=" + env["PORT"]
                )
            os.environ["URL"] = url
            main()
        finally:
            server.terminate()


if __name__ == "__main__":
    if sys.argv[1:] == ["--serve"]:
        serve()
    else:
        main()
