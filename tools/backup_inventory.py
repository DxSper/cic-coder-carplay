#!/usr/bin/env python3
"""Offline synthetic fixtures only. One dedicated archive per opaque vehicle.

Source directory: synthetic.json with exactly {"vehicle_id": "<32 lowercase
hex digits>", "generation": 0}, Cod_Master_HMI.car.bin (120 bytes),
Signature.car.bin (132 bytes), and optionally Cod_Backup_HMI.car.bin (120).
Use a random label unrelated to any real vehicle. Keep mirror presence stable.

  backup_inventory.py init ARCHIVE ID 0 SOURCE
  backup_inventory.py append ARCHIVE ID 1 SOURCE --head PREVIOUS_HEAD
  backup_inventory.py verify ARCHIVE ID 1 --head SAVED_HEAD

Save the returned head separately. Verification inventories the entire chain
through the expected latest generation. Digests detect changes, not provenance.
The tool never replaces records. Use a single local operator and stable files.
An interrupted import may leave an incomplete archive which fails verification.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import sys


MASTER = "Cod_Master_HMI.car.bin"
SIGNATURE = "Signature.car.bin"
MIRROR = "Cod_Backup_HMI.car.bin"
SIZES = {MASTER: 120, SIGNATURE: 132, MIRROR: 120}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_type(path, predicate):
    info = path.lstat()
    require(predicate(info.st_mode) and not (
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
    ), "unexpected file type or link")


def names(path):
    check_type(path, stat.S_ISDIR)
    return {entry.name for entry in path.iterdir()}


def read(path, limit):
    check_type(path, stat.S_ISREG)
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    require(len(data) <= limit, "oversized file")
    return data


def write(path, data):
    with path.open("xb") as stream:
        stream.write(data)


def encode(value):
    return (json.dumps(value, sort_keys=True, separators=(",", ":")) + "\n").encode()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_set(folder, metadata):
    entries = names(folder)
    require(entries in ({metadata, MASTER, SIGNATURE}, {metadata, *SIZES}),
            "incomplete or unexpected backup contents")
    blocks = {}
    for name in sorted(entries - {metadata}):
        data = read(folder / name, SIZES[name])
        require(len(data) == SIZES[name], "incorrect block size")
        blocks[name] = data
    return blocks


def record(vehicle, generation, previous, blocks):
    return {
        "schema": "synthetic-backup-v1",
        "vehicle_id": vehicle,
        "generation": generation,
        "role": "baseline" if generation == 0 else "snapshot",
        "previous": previous,
        "files": {name: {"size": len(data), "sha256": digest(data)}
                  for name, data in blocks.items()},
    }


def check_identity(vehicle, generation):
    require(re.fullmatch("[0-9a-f]{32}", vehicle), "invalid opaque identifier")
    require(type(generation) is int and 0 <= generation <= 99999999,
            "invalid generation")


def verify(root, vehicle, generation, head):
    check_identity(vehicle, generation)
    entries = names(root)
    require(len(entries) == generation + 1, "unexpected generation count")
    previous = None
    inventory = []
    for index in range(generation + 1):
        name = f"{index:08d}"
        require(name in entries, "missing generation")
        folder = root / name
        blocks = read_set(folder, "manifest.json")
        if inventory:
            require(blocks.keys() == inventory[0]["files"].keys(), "mirror presence changed")
        expected = record(vehicle, index, previous, blocks)
        raw = encode(expected)
        require(read(folder / "manifest.json", len(raw)) == raw,
                "vehicle, metadata or block mismatch")
        inventory.append(expected)
        previous = digest(raw)
    require(previous == head, "head mismatch")
    return {"head": previous, "inventory": inventory}


def unique_fields(pairs):
    fields = dict(pairs)
    require(len(fields) == len(pairs), "duplicate metadata field")
    return fields


def import_set(root, vehicle, generation, source, head=None):
    check_identity(vehicle, generation)
    blocks = read_set(source, "synthetic.json")
    fields = json.loads(read(source / "synthetic.json", 512).decode("utf-8"),
                        object_pairs_hook=unique_fields)
    require(fields == {"vehicle_id": vehicle, "generation": generation}
            and type(fields["generation"]) is int,
            "source identity or generation mismatch")
    if generation == 0:
        require(head is None, "baseline cannot have a predecessor")
        require(not root.resolve().is_relative_to(source.resolve()), "archive inside source")
        root.mkdir()
    else:
        prior = verify(root, vehicle, generation - 1, head)
        require(blocks.keys() == prior["inventory"][0]["files"].keys(),
                "mirror presence changed")
    folder = root / f"{generation:08d}"
    folder.mkdir()
    for name, data in blocks.items():
        write(folder / name, data)
    raw = encode(record(vehicle, generation, head, blocks))
    write(folder / "manifest.json", raw)
    return verify(root, vehicle, generation, digest(raw))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="action", required=True)
    for action in ("init", "append", "verify"):
        command = commands.add_parser(action)
        command.add_argument("archive", type=Path)
        command.add_argument("vehicle_id")
        command.add_argument("generation", type=int)
        if action != "verify":
            command.add_argument("source", type=Path)
        if action != "init":
            command.add_argument("--head", required=True)
    args = parser.parse_args()
    common = args.archive, args.vehicle_id, args.generation
    try:
        if args.action == "verify":
            result = verify(*common, args.head)
        else:
            require((args.action == "init") == (args.generation == 0),
                    "init requires zero, append requires a later generation")
            result = import_set(*common, args.source, getattr(args, "head", None))
    except (OSError, ValueError, RuntimeError) as error:
        reason = str(error) if type(error) is ValueError else "invalid input or filesystem error"
        print(f"refused: {reason}", file=sys.stderr)
        return 1
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
