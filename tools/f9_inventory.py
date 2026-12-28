"""Read-only CIC F9 inventory. Compare two swe/cafd directories in argument order.

Print JSON to stdout. Only byte counts and SHA-256 identify file changes.
Optional F9_VERSIONS.csv supplies historical group 3000 names for exact matches.
See docs/F9-REVIEW.md for the limits of this evidence.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import re

CATALOG = Path(__file__).resolve().parents[1] / "src/catalog.h"
VERSION = r"[0-9]{3}_[0-9]{3}_[0-9]{3}"
FILE = re.compile(r"cafd_000000f9\.caf\.(" + VERSION + ")", re.I | re.ASCII)
FIELDS = ("SVS", "REMOTE_HMI", "A4A", "A4A_REMOTE_APPS", "TERMINAL_UI", "CONNECTED_DRIVE")
# Group letters in the review are independent of CSV evidence ranks.
GROUPS = {("documented",) * n + ("unlisted",) * (6 - n): group
          for n, group in [(1, "A"), (2, "B"), (3, "C"), (5, "D")]}
GROUPS[("unknown",) * 6] = "U"


def catalog_versions():
    source = CATALOG.read_text(encoding="utf-8")
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    table = re.search(r"\bCATALOG\s*\[\s*\]\s*=\s*\{(.*?)\};", source, re.S)
    versions = set(re.findall(r'\{\s*"(' + VERSION + r')"\s*,', table[1])) if table else set()
    if not versions:
        raise ValueError("Cannot identify F9 versions in catalog.h")
    return versions


def history(path):
    rows = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        if not {"version", "bytes", "SHA256", *FIELDS}.issubset(reader.fieldnames or []):
            raise ValueError("Missing historical inventory columns")
        for row in reader:
            version = row["version"] or ""
            digest = (row["SHA256"] or "").lower()
            states = tuple((row[k] or "").lower() for k in FIELDS)
            if (not re.fullmatch(VERSION, version) or version in rows
                    or not re.fullmatch("[0-9a-f]{64}", digest)
                    or not re.fullmatch("[0-9]+", row["bytes"] or "")
                    or not set(states) <= {"documented", "unlisted", "unknown"}):
                raise ValueError(f"Invalid or duplicate history row {reader.line_num}")
            rows[version] = (int(row["bytes"]), digest, states)
    if not rows:
        raise ValueError("Empty historical inventory")
    return rows


def inventory(folder, reference, catalog):
    files = {}
    for path in folder.iterdir():
        match = FILE.fullmatch(path.name)
        if not match:
            continue
        version = match[1]
        if version in files or path.is_symlink() or not path.is_file():
            raise ValueError(f"Ambiguous or non-regular F9 file for {version}")
        digest = hashlib.sha256()
        size = 0
        with path.open("rb") as stream:
            for chunk in iter(lambda: stream.read(65536), b""):
                digest.update(chunk)
                size += len(chunk)
        sha = digest.hexdigest()
        row = reference.get(version)
        matched = row is not None and row[:2] == (size, sha)
        entry = {"bytes": size, "sha256": sha,
                 "history": "match" if matched else "mismatch" if row else "unknown"}
        if matched:
            entry["names"] = dict(zip(FIELDS, row[2]))
            if version not in catalog:
                entry["review_group"] = GROUPS.get(row[2], "unclassified")
        files[version] = entry
    if not files:
        raise ValueError("No F9 files found in swe/cafd directory")
    outside = sorted(files.keys() - catalog)
    return {
        "count": len(files),
        "files": files,
        "history_counts": Counter(f["history"] for f in files.values()),
        "outside_catalog": outside,
        "missing_from_edition": sorted(catalog - files.keys()),
        "review_counts": Counter(files[v].get("review_group", "unverified") for v in outside),
        "focus": {prefix: [v for v in outside if v.startswith(prefix)]
                  for prefix in ("004_", "005_018_", "007_009_")},
    }


def compare(before, after):
    changes = {}
    for version in sorted(before.keys() & after.keys()):
        fields = {k: {"before": before[version][k], "after": after[version][k]}
                  for k in ("bytes", "sha256") if before[version][k] != after[version][k]}
        if fields:
            changes[version] = fields
    return {"added": sorted(after.keys() - before.keys()),
            "removed": sorted(before.keys() - after.keys()),
            "changed": changes,
            "unchanged_count": len(before.keys() & after.keys()) - len(changes)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path, nargs="?")
    parser.add_argument("--history", type=Path, help="Local F9_VERSIONS.csv")
    args = parser.parse_args()
    try:
        catalog = catalog_versions()
        reference = history(args.history) if args.history else {}
        report = {
            "schema": 1,
            "limits": ("An unlisted name does not prove absence. File hashes and historical "
                       "names establish neither layout nor write eligibility."),
            "catalog_count": len(catalog),
            "before": inventory(args.before, reference, catalog),
        }
        if args.after:
            report["after"] = inventory(args.after, reference, catalog)
            report["comparison"] = compare(report["before"]["files"], report["after"]["files"])
    except (OSError, UnicodeError, csv.Error) as exc:
        parser.error(f"Cannot read inventory inputs ({type(exc).__name__})")
    except ValueError as exc:
        parser.error(str(exc))
    print(json.dumps(report, sort_keys=True, indent=2))


if __name__ == "__main__":
    main()
