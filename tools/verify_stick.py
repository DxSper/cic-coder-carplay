#!/usr/bin/env python3
"""Compare a trusted release ZIP or folder with a staged USB tree, read-only.

Use package_manifest once before copying and verify_manifest after copying to
retain the original baseline. The caller supplies the trusted package or digest.
"""
import argparse
import hashlib
from pathlib import Path
import stat
import zipfile

DEFAULT_LIBRARY = "CPL/libcicplay.so"


def _digest(stream):
    digest = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        digest.update(chunk)
    return digest.hexdigest()


def _checked_mode(path):
    info = path.lstat()
    if getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f"reparse point: {path.name}")
    return info.st_mode


def _entries(root):
    for path in root.iterdir():
        mode = _checked_mode(path)
        if stat.S_ISDIR(mode):
            yield from _entries(path)
        elif stat.S_ISREG(mode):
            yield path
        else:
            raise ValueError(f"unsupported file: {path.name}")


def _tree(root):
    if not stat.S_ISDIR(_checked_mode(root)):
        raise ValueError("expected a directory without links")
    return {p.relative_to(root).as_posix(): p for p in _entries(root)}


def _validate(names):
    seen = {}
    for name in names:
        parts = name.split("/")
        if any(not p or p.endswith((" ", ".")) or "\\" in p or ":" in p for p in parts):
            raise ValueError(f"invalid package path: {name!r}")
        for i in range(1, len(parts) + 1):
            prefix = "/".join(parts[:i])
            entry = (prefix, i == len(parts))
            if seen.setdefault(prefix.casefold(), entry) != entry:
                raise ValueError(f"ambiguous package path: {name!r}")


def package_manifest(package):
    """Return a detached mapping of package-relative POSIX names to SHA-256."""
    path = Path(package)
    manifest = {}
    if path.is_dir():
        files = _tree(path)
        _validate(files)
        for name, file in files.items():
            with file.open("rb") as stream:
                manifest[name] = _digest(stream)
    else:
        with zipfile.ZipFile(path) as archive:
            for member in archive.infolist():
                name = member.filename
                if member.is_dir():
                    continue
                if name in manifest or stat.S_ISLNK(member.external_attr >> 16):
                    raise ValueError(f"duplicate or linked member: {name!r}")
                with archive.open(member) as stream:
                    manifest[name] = _digest(stream)
        _validate(manifest)
    return manifest


def verify_manifest(manifest, staging, selected_library=DEFAULT_LIBRARY, *, selected_sha256=None):
    """Return sorted discrepancies (empty on success). Invalid inputs raise."""
    _validate(manifest)
    errors = []
    digest = manifest.get(selected_library)
    if not digest:
        errors.append(f"missing selected library in package: {selected_library}")
    elif digest == hashlib.sha256(b"").hexdigest():
        errors.append(f"empty selected library: {selected_library}")
    elif selected_sha256 is not None and digest != selected_sha256.lower():
        errors.append(f"selected library digest mismatch: {selected_library}")

    files = _tree(Path(staging))
    for name in manifest.keys() - files.keys():
        errors.append(f"missing: {name}")
    for name in files.keys() - manifest.keys():
        errors.append(f"extra: {name}")
    for name in files.keys() & manifest.keys():
        with files[name].open("rb") as stream:
            if _digest(stream) != manifest[name]:
                errors.append(f"changed: {name}")
    return sorted(errors)


def verify_stick(package, staging, selected_library=DEFAULT_LIBRARY, *, selected_sha256=None):
    """Compare staging to a trusted package, optionally pinning the selected library."""
    return verify_manifest(package_manifest(package), staging, selected_library,
                           selected_sha256=selected_sha256)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("staging", type=Path)
    parser.add_argument("--selected-library", default=DEFAULT_LIBRARY)
    parser.add_argument("--selected-sha256")
    args = parser.parse_args()
    try:
        errors = verify_stick(args.package, args.staging, args.selected_library,
                              selected_sha256=args.selected_sha256)
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    for error in errors:
        print(error)
    return int(bool(errors))


if __name__ == "__main__":
    raise SystemExit(main())
