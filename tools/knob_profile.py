#!/usr/bin/env python3
"""Derive an hmi_profile row from a CIC HIGH HmiMain ELF (offline, no car).

The iDrive knob gate (src/hmi_profiles.h) is the real compatibility lever: each
HmiMain build relocates the two controller vtables, so one build = one profile row.
This script reads the ELF32 SH4 .dynsym for the two _ZTV symbols and prints the row
to paste into src/hmi_profiles.h.

The member offsets (0x84/0x84/0x1e) are the CIC_L6 class layout, confirmed on
B1107-501-1123S; re-confirm them on the target unit with tools/dxknob_probe before
shipping a build (see 09-Research/hmimain-re/KNOB-RE-NOTES.md).

Usage: python tools/knob_profile.py "<build-tag>" <HmiMain.elf>
"""
import struct
import sys


def derive(path):
    data = open(path, "rb").read()
    if data[:4] != b"\x7fELF" or data[5] != 1:
        raise SystemExit("FAIL: %s is not a little-endian ELF32" % path)
    e_phoff = struct.unpack_from("<I", data, 28)[0]
    e_phentsize = struct.unpack_from("<H", data, 42)[0]
    e_phnum = struct.unpack_from("<H", data, 44)[0]
    loads, dyn = [], None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_offset, p_vaddr, _, p_filesz, p_memsz = struct.unpack_from(
            "<IIIIII", data, off)
        if p_type == 1:   # PT_LOAD
            loads.append((p_vaddr, p_memsz, p_offset))
        elif p_type == 2:  # PT_DYNAMIC
            dyn = (p_offset, p_filesz)

    def va2off(va):
        for vaddr, memsz, foff in loads:
            if vaddr <= va < vaddr + memsz:
                return foff + (va - vaddr)
        return None

    symtab_va = strtab_va = syment = None
    doff, dsize = dyn
    for i in range(0, dsize, 8):
        d_tag, d_val = struct.unpack_from("<iI", data, doff + i)
        if d_tag == 6:      # DT_SYMTAB
            symtab_va = d_val
        elif d_tag == 5:    # DT_STRTAB
            strtab_va = d_val
        elif d_tag == 11:   # DT_SYMENT
            syment = d_val
        elif d_tag == 0:    # DT_NULL
            break
    sym_off = va2off(symtab_va)
    str_off = va2off(strtab_va)
    nsym = (str_off - sym_off) // syment

    def sname(no):
        end = data.find(b"\x00", str_off + no)
        return data[str_off + no:end].decode("latin1", "replace")

    vt = {}
    for i in range(nsym):
        st_name, st_value = struct.unpack_from("<II", data, sym_off + i * syment)
        if st_name == 0:
            continue
        nm = sname(st_name)
        if nm.endswith("17CccsRotaryEncoderE"):
            vt["rot"] = st_value
        elif nm.endswith("14CccsPushButtonE"):
            vt["push"] = st_value
    return vt


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 1
    tag, path = sys.argv[1], sys.argv[2]
    vt = derive(path)
    if "rot" not in vt or "push" not in vt:
        print("FAIL: CccsRotaryEncoder / CccsPushButton vtables not found in", path)
        return 1
    print('    { "%s", 0x%08xUL, 0x%08xUL, 0x84, 0x84, 0x1e },  '
          '/* confirm offsets with tools/dxknob_probe on the unit */'
          % (tag, vt["rot"], vt["push"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
