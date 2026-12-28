"""Print the public compatibility matrix or check the committed copy."""
import argparse
import csv
import html
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "docs/COMPAT-MATRIX.md"
FIELDS = "report vehicle year origin hmi_build cafd stick_version evidence scenario outcome persistence reference".split()
GROUPS = ("E-series", "F-series", "Unknown or other chassis", "Simulations")
FEATURES = ("menu", "knob", "coding", "carplay", "rollback")


def reports(stream):
    reader = csv.DictReader(stream)
    if reader.fieldnames != FIELDS:
        raise ValueError("Unexpected report schema")
    seen = set()
    for row in reader:
        if None in row or any(not v or not v.strip() for v in row.values()):
            raise ValueError(f"Incomplete row {reader.line_num}. Use explicit unknown values.")
        row = {k: v.strip() for k, v in row.items()}
        if row["report"] in seen:
            raise ValueError(f"Duplicate report at row {reader.line_num}")
        seen.add(row["report"])
        yield row


def group(row):
    if (row["evidence"] in ("host", "qnx") or
            "synthetic" in (row["vehicle"], row["origin"])):
        return GROUPS[3]
    if re.fullmatch(r"[EF][0-9]{2}", row["vehicle"]):
        return row["vehicle"][0] + "-series"
    return GROUPS[2]


def catalog(source):
    clean = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    array = re.search(r"\bCATALOG\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;", clean, re.S)
    if not array:
        raise ValueError("Missing CATALOG array")
    entries = {}
    pattern = re.compile(r'\s*\{\s*"([^"]+)"\s*,\s*"([^"]*)"\s*,\s*"([^"]+)"\s*,'
                         r'\s*(EDITS_\w+)\s*,[^{}]+\}\s*(?:,|$)')
    body = array[1].strip()
    while body:
        match = pattern.match(body)
        if not match or match[1] in entries:
            raise ValueError("Unrecognized or duplicate CATALOG entry")
        entries[match[1]] = match.group(2, 3, 4)
        body = body[match.end():].strip()
    if not entries:
        raise ValueError("Empty CATALOG")
    return entries


def table(lines, headings, rows):
    def line(values):
        cells = [html.escape(" ".join(v.splitlines())).replace("|", "&#124;") for v in values]
        return "| " + " | ".join(cells) + " |"

    lines.extend([line(headings), line(["---"] * len(headings))])
    lines.extend(line(row) for row in rows)
    lines.append("")


def render(rows, source):
    entries = catalog(source)
    versions = {k for k in entries if re.fullmatch(r"\d{3}_\d{3}_\d{3}", k)}
    groups = {name: [] for name in GROUPS}
    rows = sorted(rows, key=lambda r: r["report"])
    for row in rows:
        groups[group(row)].append(row)

    def lookup(key, keys):
        if key == "unknown":
            return key
        return key + (" (listed)" if key in keys else " (absent)")

    lines = [
        "# CIC compatibility evidence", "",
        "Generated from [individual reports](compatibility-reports.csv) and the "
        "[coding catalogue](../src/catalog.h). Run `python -I tools/compat_matrix.py --check` "
        "to verify this page. Omit `--check` to print the Markdown.", "",
        "Each result applies only to the recorded scenario and configuration. "
        "Community reports are unverified. Host and QNX runs exercise synthetic inputs. "
        "Unknown values never match. Catalogue membership alone cannot authorize coding.", "",
    ]
    for name, items in groups.items():
        lines.extend(["## " + name, ""])
        if not items:
            lines.extend(["No reports.", ""])
            continue
        table(lines, ["Report", "Vehicle", "Year", "Origin", "HMI", "CAFD", "Stick",
                      "Evidence", "Scenario", "Outcome", "Persistence", "Reference"],
              ([r["report"], r["vehicle"], r["year"], r["origin"],
                lookup(r["hmi_build"], entries.keys() - versions), lookup(r["cafd"], versions),
                r["stick_version"], r["evidence"], r["scenario"], r["outcome"],
                r["persistence"], r["reference"]] for r in items))
        if any(r["vehicle"] == "E84" and r["outcome"] == "catalogue_refusal" for r in items):
            lines.extend(["The [E84 refusal](E84-DIAGNOSTIC.md) establishes only that "
                          "the menu displayed a refusal. Knob operation, coding and "
                          "CarPlay support remain unproven.", ""])
        if any(r["scenario"] == "third_party_plugin" for r in items):
            lines.extend(["Third-party plugin reports do not validate this USB stick, "
                          "CarPlay, coding or persistence. A CIC coding index is not "
                          "an HmiMain build or a CAFD version.", ""])
        if any(r["vehicle"] == "F11" and r["outcome"] == "reported_working" for r in items):
            lines.extend(["The F11 report leaves prior coding and the need for a write unresolved.", ""])

    lines.extend(["## Feature evidence and gaps", "",
                  "Cells list report IDs for each scenario, including refusals. A dash means "
                  "no report. A separate post-cycle check is needed to establish persistence.", ""])
    features = list(FEATURES) + sorted({r["scenario"] for r in rows} - set(FEATURES))

    def ids(items, field, value):
        return ", ".join(r["report"] for r in items if r[field] == value) or "-"

    table(lines, ["Scenario", *GROUPS],
          ([feature, *(ids(items, "scenario", feature) for items in groups.values())]
           for feature in features))
    lines.extend(["### Factory and retrofit coverage", "",
                  "Keep retrofit units separate from factory units even on the same chassis. "
                  "Record donor HMI and CAFD when available. Unknown origin stays separate.", ""])
    origins = ["factory", "retrofit", "unknown"]
    physical = GROUPS[:3]
    origins += sorted({r["origin"] for g in physical for r in groups[g]} - set(origins))
    table(lines, ["Origin", *physical],
          ([origin, *(ids(groups[g], "origin", origin) for g in physical)] for origin in origins))

    lines.extend(["## Catalogue evidence", "",
                  f"CAFD versions ({len(versions)}) and HMI builds "
                  f"({len(entries) - len(versions)}) are counted by distinct key. "
                  "`theorique` means dictionary layout evidence only.", ""])
    table(lines, ["HMI build", "I-Stufe", "Catalogue grade", "Edit set"],
          ([key, *entries[key]] for key in sorted(entries.keys() - versions)))
    if entries.get("B1107-501-1123S", ("", ""))[1] == "voiture":
        if not re.search(r"F30 was coded on the car and survived a power cycle; the F10"
                         r"\s*\*?\s*\(same build\) is bench-validated, car acceptance pending", source):
            raise ValueError("Review changed F30/F10 evidence in catalog.h")
        lines.extend(["The catalogue notes for B1107-501-1123S distinguish **F30** "
                      "(coding survived a power cycle) from **F10** (bench validation only, "
                      "vehicle acceptance pending). These notes do not establish end-to-end "
                      "CarPlay operation or the origin of either unit.", ""])
    for grade, edits in sorted({entries[k][1:] for k in versions}):
        keys = sorted(k for k in versions if entries[k][1:] == (grade, edits))
        lines.extend([f"### {grade} / {edits} ({len(keys)} CAFD keys)", ""])
        for i in range(0, len(keys), 6):
            lines.append(" ".join(f"`{k}`" for k in keys[i:i+6]))
        lines.append("")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail if the checked-in page differs")
    args = parser.parse_args()
    with (ROOT / "docs/compatibility-reports.csv").open(encoding="utf-8-sig", newline="") as stream:
        page = render(reports(stream), (ROOT / "src/catalog.h").read_text(encoding="utf-8"))
    if args.check:
        if not DOC.exists() or DOC.read_text(encoding="utf-8") != page:
            sys.exit("Regenerate docs/COMPAT-MATRIX.md with tools/compat_matrix.py")
    else:
        sys.stdout.write(page)


if __name__ == "__main__":
    main()
