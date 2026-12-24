#!/usr/bin/env python3
"""Generate or verify SHA256SUMS for package files in a dedicated directory."""
import argparse
import hashlib
from pathlib import Path
import re

SUFFIXES = (".zip", ".exe", ".tar.gz", ".deb")


def package_files(directory):
    files = sorted(p for p in directory.iterdir()
                   if p.is_file() and p.name.endswith(SUFFIXES))
    if not files:
        raise ValueError("no package files found")
    if any(not re.fullmatch(r"[A-Za-z0-9_.-]+", p.name) for p in files):
        raise ValueError("unexpected package filename")
    return files


def digest(path):
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(block)
    return sha.hexdigest()


def manifest(directory):
    return "".join(f"{digest(p)}  {p.name}\n" for p in package_files(directory))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("generate", "verify"))
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        expected = manifest(args.directory)
        sums = args.directory / "SHA256SUMS"
        if args.mode == "generate":
            sums.write_text(expected, encoding="ascii", newline="\n")
        elif sums.read_text(encoding="ascii") != expected:
            raise ValueError("checksum mismatch or unexpected/missing package")
        print(f"{args.mode}: {len(expected.splitlines())} package(s)")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"ERROR: {exc}\n")


if __name__ == "__main__":
    main()
