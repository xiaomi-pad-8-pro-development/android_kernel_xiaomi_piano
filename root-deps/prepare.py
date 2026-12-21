#!/usr/bin/env python3
"""Resolve the three root dependencies without changing their worktrees."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".piano-root"
SOURCES = {"SukiSU": "kernel", "NoMount": "kernel/src", "SUSFS": "kernel_patches"}


def git(*args, cwd=ROOT, **kwargs):
    return subprocess.run(["git", *args], cwd=cwd, check=True,
                          stdout=subprocess.PIPE, **kwargs).stdout


def resolve(name, pinned):
    path = "root-deps/" + name
    repo = ROOT / path
    if not (repo / ".git").exists():
        git("submodule", "update", "--init", "--checkout", "--", path)
    if pinned:
        rev = git("rev-parse", ":" + path).decode().strip()
        if subprocess.run(["git", "cat-file", "-e", rev], cwd=repo).returncode:
            git("fetch", "--no-tags", "origin", rev, cwd=repo)
        return rev
    branch = git("config", "-f", ".gitmodules", "submodule." + name + ".branch").decode().strip()
    ref = "refs/heads/" + branch
    depth = ["--depth=1"] if git("rev-parse", "--is-shallow-repository", cwd=repo).strip() == b"true" else []
    for attempt in range(3):
        try:
            git("fetch", "--quiet", "--no-tags", *depth, "origin", ref, cwd=repo)
            break
        except subprocess.CalledProcessError:
            if attempt == 2:
                raise SystemExit(f"Failed to fetch {name}/{branch}. Use ROOT_DEPS=pinned for an offline build.")
            time.sleep(2 ** attempt)
    return git("rev-parse", "FETCH_HEAD", cwd=repo).decode().strip()


def export(name, rev, stage):
    dest = stage / name
    dest.mkdir()
    repo = ROOT / "root-deps" / name
    archive = git("archive", rev + ":" + SOURCES[name], cwd=repo)
    subprocess.run(["tar", "-xf", "-"], cwd=dest, input=archive, check=True)
    if name == "SUSFS":
        # The piano kernel already carries the 6.6 integration. Keep the
        # device input filter and the extra NoMount Makefile entry.
        patch = (dest / "50_add_susfs_in_gki-android15-6.6.patch").read_bytes()
        patch = patch.replace(b'if (type != EV_SYN)', b'if (type != EV_SYN && type != EV_ABS)')
        if b"obj-$(CONFIG_KSU_SUSFS) += susfs.o" not in (ROOT / "fs/Makefile").read_bytes():
            raise SystemExit("Missing piano SUSFS build rule")
        git("apply", "--reverse", "--check", "--exclude=fs/Makefile", "-", input=patch)
    else:
        patch = ROOT / "root-deps" / "piano" / (name + ".patch")
        subprocess.run(["git", "apply", "--no-index", str(patch)], cwd=dest, check=True)
    if name == "SukiSU":
        (dest / "piano-revision").write_text(rev[:8] + "\n")
        if not (dest / "preinit/blob.S").is_file():
            raise SystemExit("SukiSU preinit assembly missing")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pinned", action="store_true", help="use the kernel index gitlinks")
    args = parser.parse_args()
    CACHE.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
        stage = Path(tmp)
        revisions = {}
        for name in SOURCES:
            rev = resolve(name, args.pinned)
            print(f"{name} {rev}", flush=True)
            revisions[name] = rev
            try:
                export(name, rev, stage)
            except subprocess.CalledProcessError as error:
                raise SystemExit(f"Cannot prepare {name} at {rev}. Check the source and piano patches.") from error
        (stage / "root-revisions.json").write_text(json.dumps(revisions, indent=2) + "\n")
        current = CACHE / "current"
        with tempfile.TemporaryDirectory(dir=CACHE) as backup:
            previous = Path(backup) / "previous"
            if current.exists():
                current.rename(previous)
            try:
                stage.rename(current)
            except OSError:
                if previous.exists():
                    previous.rename(current)
                raise


if __name__ == "__main__":
    main()
