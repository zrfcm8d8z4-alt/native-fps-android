#!/usr/bin/env python3
"""Run the regression checks relevant to a Git change. Unknown source paths run all checks."""
import argparse
import fnmatch
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
MATRIX = ROOT / "tools/regression_matrix.json"


def matches(path, patterns):
    return any(fnmatch.fnmatchcase(path, pattern) for pattern in patterns)


def select_checks(matrix, paths):
    if paths is None:
        return list(matrix["checks"])
    selected = set(matrix["always"])
    for path in paths:
        if matches(path, matrix["full_paths"]):
            return list(matrix["checks"])
        matched = False
        for group in matrix["groups"]:
            if matches(path, group["paths"]):
                selected.update(group["checks"])
                matched = True
        # Unclassified code and assets deserve a full run. Documentation alone
        # can use the baseline checks.
        if not matched and not (path.endswith(".md") or path.startswith("docs/")):
            return list(matrix["checks"])
    return [name for name in matrix["checks"] if name in selected]


def validate(matrix, root=ROOT):
    if matrix.get("version") != 1:
        raise ValueError("Unsupported regression matrix version")
    checks = matrix["checks"]
    if not checks or not matrix["always"]:
        raise ValueError("Missing checks or baseline")
    for name in matrix["always"] + [n for g in matrix["groups"] for n in g["checks"]]:
        if name not in checks:
            raise ValueError(f"Unknown check: {name}")
    for name, check in checks.items():
        kind = check["kind"]
        if kind not in ("cpp", "java", "python"):
            raise ValueError(f"Unknown check kind: {name}")
        sources = check["sources"] if kind == "java" else [check["source"]]
        if not sources or (kind == "java" and not check.get("main")):
            raise ValueError(f"Missing sources or main: {name}")
        for source in sources:
            path = Path(source)
            if path.is_absolute() or ".." in path.parts or not (root / path).is_file():
                raise ValueError(f"Missing or invalid source for {name}: {source}")


def changed_paths(base, head):
    if not base or not re.fullmatch(r"[0-9a-fA-F]{40}", base) or set(base) == {"0"}:
        return None
    if head != "HEAD" and not re.fullmatch(r"[0-9a-fA-F]{40}", head):
        return None
    result = subprocess.run(
        ["git", "diff", "--no-renames", "--name-only", "-z", base, head, "--"],
        cwd=ROOT, capture_output=True, check=False)
    if result.returncode:
        print("Cannot resolve Git range; running all checks.", flush=True)
        return None
    return [p.decode("utf-8", "surrogateescape") for p in result.stdout.split(b"\0") if p]


def run_check(name, check, work):
    print(f"::group::Regression: {name}", flush=True)
    kind = check["kind"]
    if kind == "cpp":
        exe = str(work / name)
        commands = [["g++", "-std=c++20", "-O2", "-Wall", "-Wextra", check["source"], "-o", exe], [exe]]
    elif kind == "java":
        out = work / name
        out.mkdir()
        commands = [["javac", "-d", str(out), *check["sources"]],
                    ["java", "-cp", str(out), check["main"]]]
    else:
        source = Path(check["source"])
        commands = [[sys.executable, str(source)]]
    try:
        for command in commands:
            subprocess.run(command, cwd=ROOT, check=True, timeout=180)
    finally:
        print("::endgroup::", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--base")
    parser.add_argument("--head", default="HEAD")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    matrix = json.loads(MATRIX.read_text(encoding="utf-8"))
    validate(matrix)
    paths = None if args.all else changed_paths(args.base, args.head)
    names = select_checks(matrix, paths)
    print("Selected regression checks: " + ", ".join(names), flush=True)
    if args.list:
        return
    with tempfile.TemporaryDirectory(prefix="district-checks-") as tmp:
        for name in names:
            run_check(name, matrix["checks"][name], Path(tmp))


if __name__ == "__main__":
    main()
