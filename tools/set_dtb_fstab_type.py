#!/usr/bin/env python3
"""Switch the first-stage fstab type in an Exynos9810 DTB between ext4 and erofs.

The DTS sources describe system, vendor and odm as ext4. The EROFS release
needs the same kernels with an erofs fstab type, so the packaged DTB is
rewritten in place. Only FDT "type" properties whose value is exactly the old
type are changed, and their length field is updated to match.

Usage: set_dtb_fstab_type.py <dtb> <ext4|erofs> [expected-count]
       set_dtb_fstab_type.py <dtb> --check <ext4|erofs> <expected-count>
       (--check changes nothing; it fails unless exactly expected-count
       entries have the given type and none have the other type)
"""
import struct
import sys

FDT_MAGIC = 0xD00DFEED
FDT_BEGIN_NODE, FDT_END_NODE, FDT_PROP, FDT_NOP, FDT_END = 1, 2, 3, 4, 9
TYPES = ("ext4", "erofs")


def align4(n: int) -> int:
    return (n + 3) & ~3


def convert_blob(blob: bytearray, base: int, old: bytes, new: bytes) -> int:
    magic, total, off_struct, off_strings = struct.unpack_from(">IIII", blob, base)
    if magic != FDT_MAGIC:
        return 0
    size_struct = struct.unpack_from(">I", blob, base + 36)[0]
    pos = base + off_struct
    end = pos + size_struct
    strings = base + off_strings
    count = 0
    while pos < end:
        token = struct.unpack_from(">I", blob, pos)[0]
        pos += 4
        if token == FDT_BEGIN_NODE:
            name_end = blob.index(b"\0", pos)
            pos = align4(name_end + 1)
        elif token == FDT_PROP:
            length, nameoff = struct.unpack_from(">II", blob, pos)
            value = pos + 8
            name_end = blob.index(b"\0", strings + nameoff)
            name = bytes(blob[strings + nameoff:name_end])
            if name == b"type" and bytes(blob[value:value + length]) == old + b"\0":
                # Both values plus their NUL fit in the same 8 aligned bytes,
                # so the struct block layout does not move.
                if align4(len(old) + 1) != align4(len(new) + 1):
                    raise SystemExit("fstab type sizes do not share one aligned slot")
                slot = align4(length)
                blob[value:value + slot] = (new + b"\0").ljust(slot, b"\0")
                struct.pack_into(">I", blob, pos, len(new) + 1)
                count += 1
            pos = align4(value + length)
        elif token in (FDT_END_NODE, FDT_NOP):
            continue
        elif token == FDT_END:
            break
        else:
            raise SystemExit(f"unexpected FDT token {token} at {pos - 4:#x}")
    return count


def convert_all(blob: bytearray, old: bytes, new: bytes) -> int:
    # A packaged Exynos DTB image holds several FDT blobs; walk each one.
    count = 0
    base = blob.find(struct.pack(">I", FDT_MAGIC))
    while base >= 0:
        total = struct.unpack_from(">I", blob, base + 4)[0]
        count += convert_blob(blob, base, old, new)
        base = blob.find(struct.pack(">I", FDT_MAGIC), base + max(total, 4))
    return count


def main() -> None:
    if len(sys.argv) == 5 and sys.argv[2] == "--check" and sys.argv[3] in TYPES:
        path, want, expected = sys.argv[1], sys.argv[3], int(sys.argv[4])
        other = TYPES[0] if want == TYPES[1] else TYPES[1]
        blob = bytearray(open(path, "rb").read())
        # Converting a scratch copy counts the entries of each type.
        have = convert_all(bytearray(blob), want.encode(), other.encode())
        stray = convert_all(bytearray(blob), other.encode(), want.encode())
        if have != expected or stray:
            raise SystemExit(f"{path}: {have} {want} and {stray} {other} fstab entries, expected {expected} {want}")
        print(f"{path}: {have} {want} fstab entries")
        return

    if len(sys.argv) not in (3, 4) or sys.argv[2] not in TYPES:
        raise SystemExit(__doc__)
    path, target = sys.argv[1], sys.argv[2]
    expected = int(sys.argv[3]) if len(sys.argv) == 4 else None
    new = target.encode()
    old = (TYPES[0] if target == TYPES[1] else TYPES[1]).encode()
    blob = bytearray(open(path, "rb").read())

    count = convert_all(blob, old, new)

    if expected is not None and count != expected:
        raise SystemExit(f"{path}: changed {count} fstab entries, expected {expected}")
    with open(path, "wb") as f:
        f.write(blob)
    print(f"{path}: {count} fstab entries set to {target}")


if __name__ == "__main__":
    main()
