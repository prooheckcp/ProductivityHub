#!/usr/bin/env python3
"""Runs the QA harness scripts (native/scripts/qa/*.qa) against a fresh scratch
copy of the test data, one process per script, and prints a pass/fail table.

  python3 native/scripts/qa/run_qa.py [--build build/qa] [--theme indigo] [script ...]

Safety: every run uses SHIBA_USER_DATA_DIR=<scratch>, SHIBA_HEARTBEAT_PORT=0,
SHIBA_ALERTS_LOG_ONLY=1 and -ApplePersistenceIgnoreState YES; the QA mode is
off-screen and offline, suppresses URL opens and file dialogs, and the bundle is
unregistered from LaunchServices after each run.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
NATIVE = HERE.parent.parent
SRC_DATA = Path("/private/tmp/claude-501/shiba-core-data/userData")
QA_ROOT = Path("/private/tmp/claude-501/shiba-qa")
LSREGISTER = "/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"


def build_dict(out: Path) -> Path:
    """Every string literal in the UI sources plus the English catalogue, so
    `dump` can name the items it lists (the harness hashes each candidate in the
    item's own ID scope)."""
    words = set()
    lit = re.compile(r'"((?:[^"\\\n]|\\.){1,80})"')
    for root in (NATIVE / "ui" / "src", NATIVE / "app" / "src"):
        for p in root.rglob("*.[ch]pp"):
            try:
                for m in lit.finditer(p.read_text(errors="ignore")):
                    words.add(m.group(1).encode().decode("unicode_escape", errors="ignore"))
            except Exception:
                pass
    suffixes = sorted(w for w in words if w.startswith("##"))

    def walk(x):
        if isinstance(x, dict):
            for v in x.values():
                yield from walk(v)
        elif isinstance(x, str):
            yield x

    loc = list(walk(json.loads((NATIVE / "assets" / "locales" / "en.json").read_text())))
    words.update(loc)
    for v in loc:
        for s in suffixes:
            words.add(v + s)
    path = out / "labels.txt"
    path.write_text("\n".join(sorted(w for w in words if w and "\n" not in w)) + "\n")
    return path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=str(NATIVE / "build" / "qa"))
    ap.add_argument("--theme", default="")
    ap.add_argument("--timeout", type=int, default=420)
    ap.add_argument("--keep-data", action="store_true", help="reuse one data copy for all scripts")
    ap.add_argument("scripts", nargs="*")
    a = ap.parse_args()

    bundle = Path(a.build) / "app" / "Shiba Track.app"
    exe = bundle / "Contents" / "MacOS" / "Shiba Track"
    if not exe.exists():
        print(f"no app at {exe}; build ShibaTrack in {a.build} first", file=sys.stderr)
        return 2
    scripts = [Path(s) if s.endswith(".qa") and Path(s).exists() else HERE / (s if s.endswith(".qa") else s + ".qa") for s in a.scripts]
    if not scripts:
        scripts = sorted(HERE.glob("*.qa"))
    out = QA_ROOT / "out"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    data = QA_ROOT / "userData"
    labels = build_dict(out)

    def fresh_data():
        shutil.rmtree(data, ignore_errors=True)
        shutil.copytree(SRC_DATA, data, symlinks=True)

    fresh_data()
    rows = []
    for i, sc in enumerate(scripts):
        if i > 0 and not a.keep_data:
            fresh_data()
        env = dict(os.environ)
        env.update({
            "SHIBA_QA_SCRIPT": str(sc), "SHIBA_QA_OUT": str(out), "SHIBA_QA_DICT": str(labels),
            "SHIBA_USER_DATA_DIR": str(data), "SHIBA_HEARTBEAT_PORT": "0", "SHIBA_ALERTS_LOG_ONLY": "1",
            "SHIBA_LANG": "en",
        })
        env.pop("SHIBA_SCREENSHOT", None)
        env.pop("SHIBA_ALLOW_REAL_DATA", None)
        if a.theme:
            env["SHIBA_THEME"] = a.theme
        log = out / f"{sc.stem}.log"
        before = sum(1 for _ in open(out / "results.tsv")) if (out / "results.tsv").exists() else 0
        t0 = time.time()
        with open(log, "w") as lf:
            try:
                p = subprocess.run([str(exe), "-ApplePersistenceIgnoreState", "YES"], env=env, stdout=lf, stderr=subprocess.STDOUT,
                                   timeout=a.timeout)
                code = p.returncode
            except subprocess.TimeoutExpired:
                code = "timeout"
        subprocess.run([LSREGISTER, "-u", str(bundle)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        after = sum(1 for _ in open(out / "results.tsv")) if (out / "results.tsv").exists() else 0
        status = "ok" if code in (0, 1) else f"CRASH({code})"
        print(f"{sc.stem:24s} exit={code} {time.time() - t0:5.1f}s  {after - before} tests  {status}", flush=True)
        if code not in (0, 1) and after == before:
            with open(out / "results.tsv", "a") as rf:
                rf.write(f"{sc.stem}\t(whole script)\tFAIL\tprocess ended with {code}; see {log}\n")
    # Table
    total = failed = 0
    print()
    for line in open(out / "results.tsv"):
        parts = line.rstrip("\n").split("\t")
        if len(parts) < 3:
            continue
        total += 1
        failed += parts[2] != "PASS"
        print(f"{parts[2]:4s}  {parts[0]:18s} {parts[1]:44s} {parts[3] if len(parts) > 3 else ''}")
    print(f"\n{total - failed}/{total} passed; logs and screenshots in {out}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
