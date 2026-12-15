#!/usr/bin/env python3
"""Compile and execute the language reference; header comments are test oracles."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1] / "examples/reference"
compiler = Path(sys.argv[1]).resolve()


def run(args, stdin=""):
    return subprocess.run([str(arg) for arg in args], input=stdin, text=True,
                          encoding="utf-8", errors="replace", capture_output=True,
                          timeout=30)


def verify():
    passed = {"output": 0, "compile": 0, "runtime": 0}
    failures = []
    with tempfile.TemporaryDirectory() as directory:
        exe = Path(directory) / ("example.exe" if os.name == "nt" else "example")
        for path in sorted(root.rglob("*.hell")):
            headers = {}
            for line in path.read_text(encoding="utf-8").splitlines():
                if not line.startswith("// "):
                    break
                key, separator, value = line[3:].partition(": ")
                if separator:
                    headers[key] = value
            if not {"stdout", "error"} & headers.keys():
                # Library modules are tested via an importing entry point.
                assert path.is_relative_to(root / "lib"), path
                continue
            name = path.relative_to(root)
            error = headers.get("error")
            command = "check" if error == "compile" else "build"
            args = [compiler, command, path]
            if command == "build":
                args += ["-o", exe]
            result = run(args)
            if error == "compile":
                if result.returncode != 0:
                    passed["compile"] += 1
                else:
                    failures.append(f"{name}: unexpectedly compiled")
                continue
            if result.returncode != 0:
                failures.append(f"{name}: compilation failed\n{result.stderr}")
                continue
            result = run([exe], json.loads(headers.get("stdin", '""')))
            if error == "runtime":
                if result.returncode != 0:
                    passed["runtime"] += 1
                else:
                    failures.append(f"{name}: unexpectedly succeeded")
            else:
                expected = json.loads(headers["stdout"])
                if result.returncode == 0 and result.stdout == expected:
                    passed["output"] += 1
                else:
                    failures.append(f"{name}: expected {expected!r}, got {result.stdout!r}\n{result.stderr}")
    for failure in failures:
        print(failure, file=sys.stderr)
    print(f"Reference: {passed['output']} executable examples, {passed['compile']} static errors, "
          f"{passed['runtime']} runtime errors passed; {len(failures)} failures.")
    return bool(failures)


if __name__ == "__main__":
    sys.exit(verify())
