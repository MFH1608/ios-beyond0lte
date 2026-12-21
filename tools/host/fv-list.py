#!/usr/bin/env python3
"""List the FFS files of a UEFI firmware device image, looking inside the LZMA
compressed volume that EDK2 produces for FD images like SILICIUM_UEFI.fd.

The point is to answer "is B2LTouchDxe really inside the firmware?" without
flashing it: a file's name only exists in its UI section, which is invisible in
the raw FD because FVMAIN_COMPACT is compressed.  No dependency outside the
standard library.

    tools/host/fv-list.py out/beyond0lte-boot-9/SILICIUM_UEFI.fd
    tools/host/fv-list.py SILICIUM_UEFI.fd --grep TouchDxe
"""
import argparse
import lzma
import struct
import sys
import uuid

LZMA_GUID = uuid.UUID("EE4E5898-3914-4259-9D6E-DC7BD79403CF").bytes_le
TIANO_GUID = uuid.UUID("A31280AD-481E-41B6-95E8-127F4C984779").bytes_le
FV_SIGNATURE = b"_FVH"

SECTION_UI = 0x15
SECTION_GUID_DEFINED = 0x02
SECTION_FV_IMAGE = 0x17
SECTION_PE32 = 0x10

FILE_TYPES = {
    0x01: "RAW", 0x02: "FREEFORM", 0x03: "SEC", 0x04: "PEI_CORE", 0x05: "DXE_CORE",
    0x06: "PEIM", 0x07: "DRIVER", 0x08: "COMBINED_PEIM_DRIVER", 0x09: "APPLICATION",
    0x0A: "SMM", 0x0B: "FIRMWARE_VOLUME_IMAGE", 0x0C: "COMBINED_SMM_DXE",
    0x0D: "SMM_CORE", 0x0E: "MM_STANDALONE", 0x0F: "MM_CORE_STANDALONE",
    0xF0: "FFS_PAD",
}


def u24(b, at):
    return int.from_bytes(b[at:at + 3], "little")


def sections(body, depth, out):
    at, end = 0, len(body)
    while at + 4 <= end:
        size = u24(body, at)
        kind = body[at + 3]
        if size == 0xFFFFFF:
            size = struct.unpack_from("<I", body, at + 4)[0]
            header = 8
        else:
            header = 4
        if size < header or at + size > end:
            return
        data = body[at + header:at + size]
        if kind == SECTION_UI and len(data) >= 2:
            name = data.decode("utf-16-le", "replace").rstrip("\x00")
            if name:
                out[-1]["ui"].append(name)
        elif kind == SECTION_FV_IMAGE:
            volume(data, depth + 1, out)
        elif kind == SECTION_GUID_DEFINED and len(data) >= 20:
            guid = data[:16]
            data_offset, _attributes = struct.unpack_from("<HH", data, 16)
            # DataOffset counts from the start of the section header, not from the GUID.
            payload = data[max(data_offset - header, 20):]
            if guid == LZMA_GUID:
                try:
                    payload = lzma.decompress(payload, format=lzma.FORMAT_ALONE)
                except lzma.LZMAError as error:
                    print(f"# LZMA section at depth {depth}: {error}", file=sys.stderr)
                    payload = b""
                if payload:
                    if payload[0x28:0x2C] == FV_SIGNATURE:
                        volume(payload, depth + 1, out)
                    else:
                        sections(payload, depth + 1, out)
            elif guid == TIANO_GUID:
                print("# Tiano-compressed section skipped", file=sys.stderr)
        at += (size + 3) & ~3


def volume(image, depth, out):
    if len(image) < 0x38 or image[0x28:0x2C] != FV_SIGNATURE:
        return
    header_length, _ext = struct.unpack_from("<HH", image, 0x30)
    length = struct.unpack_from("<Q", image, 0x20)[0]
    if header_length < 0x38 or length > len(image):
        length = len(image)
    at = header_length
    while at + 24 <= length:
        name = image[at:at + 16]
        kind = image[at + 18]
        size = u24(image, at + 20)
        # Free space has Type 0xFF; a PAD file (type 0xF0) legitimately uses an all-0xFF GUID.
        if kind == 0xFF or size < 24 or at + size > length:
            break
        entry = {"guid": uuid.UUID(bytes_le=name), "type": kind, "size": size, "ui": []}
        out.append(entry)
        sections(image[at + 24:at + size], depth, out)
        at += (size + 7) & ~7
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("fd", help="firmware device image (e.g. SILICIUM_UEFI.fd)")
    parser.add_argument("--grep", default=None, help="only files whose name or GUID contains this text")
    args = parser.parse_args()

    image = open(args.fd, "rb").read()
    files = []
    volume(image, 0, files)
    if not files:
        sys.exit("no firmware volume found (is this an FD image?)")
    shown = 0
    for entry in files:
        text = " ".join(entry["ui"]) if entry["ui"] else ""
        row = f"{entry['guid']}  {FILE_TYPES.get(entry['type'], hex(entry['type'])):<14} {entry['size']:>9}  {text}"
        if args.grep and args.grep.lower() not in row.lower():
            continue
        print(row)
        shown += 1
    print(f"# {shown} of {len(files)} files", file=sys.stderr)


if __name__ == "__main__":
    main()