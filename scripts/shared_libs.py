#!/usr/bin/env python3
"""The libraries of other projects that are copied here, and where they come from: libs.lock.

Usage: python3 scripts/shared_libs.py          check that the copies are those of libs.lock
       python3 scripts/shared_libs.py DIR      take them again from DIR, a checkout of their project, and rewrite libs.lock

A copy is never changed here: the change goes to its project, then comes back with the second command.
"""
import hashlib
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK = ROOT / "libs.lock"

def sha256(data):
    return hashlib.sha256(data).hexdigest()

def git(folder, *args):
    return subprocess.run(["git", "-C", str(folder), *args], check=True, capture_output=True, text=True).stdout.strip()

text = LOCK.read_text().splitlines()
comments = [line for line in text if line.startswith("#")]
locked = [line.split() for line in text if line.strip() and not line.startswith("#")]   # sha256, file, repository, commit
if not locked or any(len(entry) != 4 for entry in locked):
    sys.exit("libs.lock: each line is a sha256, a file, a repository and a commit")

if len(sys.argv) > 2:
    sys.exit(__doc__)
if len(sys.argv) == 2:
    source = Path(sys.argv[1])
    names = [name for _, name, _, _ in locked]
    missing = [name for name in names if not (source / name).is_file()]
    if missing:
        sys.exit(f"{source} has no {', '.join(missing)}")
    # a commit that does not hold these very files is marked: it must not be published
    commit = git(source, "rev-parse", "HEAD") + ("-modified" if git(source, "status", "--porcelain", "--", *names) else "")
    for entry in locked:
        data = (source / entry[1]).read_bytes()
        (ROOT / entry[1]).write_bytes(data)
        entry[0], entry[3] = sha256(data), commit
    LOCK.write_text("\n".join(comments + ["  ".join(entry) for entry in locked]) + "\n")

changed = [name for digest, name, _, _ in locked if not (ROOT / name).is_file() or sha256((ROOT / name).read_bytes()) != digest]
if changed:
    sys.exit(f"{', '.join(changed)}: not the file of libs.lock. Change it in its own project, then run make update-libs")
for _, name, repository, commit in locked:
    print(f"{name}: {repository} at {commit[:7]}{' with changes that are not committed there' if commit.endswith('-modified') else ''}")
