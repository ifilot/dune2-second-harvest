#!/usr/bin/env python3
"""Fail-closed structural parser for the pinned DUNE2.EXE image.

The parser reports MZ geometry, the MZ relocation table, and the Borland FBOV
trailer/directory.  It intentionally preserves the directory's four words
without assigning undocumented semantics to them.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
from dune2_reference import DEFAULT, ORIGINAL as EXPECTED_SHA256, reference_file


ROOT = Path(__file__).resolve().parent.parent
FBOV_HEADER_SIZE = 16
FBOV_ENTRY_SIZE = 8


def u16(data: bytes, off: int) -> int:
    if off < 0 or off + 2 > len(data):
        raise ValueError(f"word outside file at 0x{off:x}")
    return struct.unpack_from("<H", data, off)[0]


def u32(data: bytes, off: int) -> int:
    if off < 0 or off + 4 > len(data):
        raise ValueError(f"dword outside file at 0x{off:x}")
    return struct.unpack_from("<I", data, off)[0]


def parse(data: bytes, expected_sha256: str | None = EXPECTED_SHA256) -> dict:
    """Parse one executable. Pass expected_sha256=None only for mutation tests."""
    digest = hashlib.sha256(data).hexdigest()
    if expected_sha256 is not None and digest != expected_sha256:
        raise ValueError(f"reference hash mismatch: got {digest}, expected {expected_sha256}")
    if len(data) < 28:
        raise ValueError("truncated MZ header")
    fields = struct.unpack_from("<14H", data, 0)
    (magic, last_page_bytes, pages, relocation_count, header_paragraphs,
     minalloc, maxalloc, ss, sp, checksum, ip, cs, relocation_table,
     overlay_number) = fields
    if magic != 0x5A4D:
        raise ValueError("missing MZ signature")
    if pages == 0 or last_page_bytes > 511:
        raise ValueError("invalid MZ page count")
    mz_file_end = pages * 512 - (512 - last_page_bytes if last_page_bytes else 0)
    if mz_file_end < 28 or mz_file_end > len(data):
        raise ValueError("MZ page geometry extends outside file")
    header_size = header_paragraphs * 16
    if header_size < 28 or header_size > mz_file_end:
        raise ValueError("invalid MZ header paragraph count")
    reloc_start = relocation_table
    reloc_end = reloc_start + relocation_count * 4
    if reloc_start < 28 or reloc_end > header_size:
        raise ValueError("MZ relocation table is outside the header")
    if overlay_number != 0:
        raise ValueError("unexpected nonzero MZ overlay number")
    # MZ page geometry identifies the resident image boundary, including header.
    if mz_file_end == len(data):
        raise ValueError("pinned game has no appended overlay payload")
    if data[mz_file_end:mz_file_end + 4] != b"FBOV":
        raise ValueError(f"missing FBOV trailer at MZ end 0x{mz_file_end:x}")
    if mz_file_end + FBOV_HEADER_SIZE > len(data):
        raise ValueError("truncated FBOV header")

    load_image_size = mz_file_end - header_size
    relocations = []
    for index in range(relocation_count):
        at = reloc_start + index * 4
        offset, segment = struct.unpack_from("<HH", data, at)
        target = segment * 16 + offset
        if target + 2 > load_image_size:
            raise ValueError(f"MZ relocation {index} points outside resident image")
        relocations.append({
            "index": index,
            "record_file_offset": at,
            "offset": offset,
            "segment": segment,
            "load_image_linear_offset": target,
        })

    fbov_size = u32(data, mz_file_end + 4)
    directory_file_offset = u32(data, mz_file_end + 8)
    directory_count = u16(data, mz_file_end + 12)
    reserved = u16(data, mz_file_end + 14)
    payload_start = mz_file_end + FBOV_HEADER_SIZE
    actual_payload_size = len(data) - payload_start
    if fbov_size != actual_payload_size:
        raise ValueError("FBOV payload size does not match physical trailing bytes")
    if reserved != 0:
        raise ValueError("nonzero FBOV reserved word")
    directory_end = directory_file_offset + directory_count * FBOV_ENTRY_SIZE
    if directory_file_offset < header_size or directory_end > mz_file_end:
        raise ValueError("FBOV directory is outside resident image")

    directory = []
    overlay_records = []
    for index in range(directory_count):
        at = directory_file_offset + index * FBOV_ENTRY_SIZE
        words = struct.unpack_from("<4H", data, at)
        entry = {
            "index": index,
            "file_offset": at,
            "raw_words": list(words),
            "word0": words[0],
            "word1": words[1],
            "word2": words[2],
            "word3": words[3],
            "kind": "overlay_segment_header" if words[2] == 3 else "unclassified",
        }
        if words[2] == 3:
            segment, stub_size, kind, group = words
            header_file_offset = header_size + segment * 16
            if header_file_offset + 16 > mz_file_end:
                raise ValueError(f"overlay metadata record {index} points outside resident image")
            marker, reserved0, body_offset, code_size, relocation_size, entry_count, reserved1 = (
                struct.unpack_from("<HHIHHHH", data, header_file_offset)
            )
            if marker != 0x3FCD:
                raise ValueError(f"overlay metadata record {index} lacks CD3F segment marker")
            if reserved0 != 0 or reserved1 != 0:
                raise ValueError(f"overlay metadata record {index} has nonzero reserved header word")
            expected_stub_size = 32 + entry_count * 5
            if stub_size != expected_stub_size:
                raise ValueError(f"overlay metadata record {index} stub extent disagrees with entry count")
            stub_end = header_file_offset + stub_size
            if stub_end > mz_file_end:
                raise ValueError(f"overlay metadata record {index} stub segment exceeds resident image")
            if relocation_size & 1:
                raise ValueError(f"overlay metadata record {index} relocation byte count is odd")
            body_end_offset = body_offset + code_size + relocation_size
            if body_end_offset > fbov_size:
                raise ValueError(f"overlay metadata record {index} body extends outside FBOV payload")
            code_file_offset = payload_start + body_offset
            relocation_file_offset = code_file_offset + code_size
            relocation_offsets = list(struct.unpack_from(
                f"<{relocation_size // 2}H", data, relocation_file_offset
            )) if relocation_size else []
            if any(relocation + 2 > code_size for relocation in relocation_offsets):
                raise ValueError(f"overlay metadata record {index} relocation points outside code body")
            stubs = []
            for ordinal in range(entry_count):
                stub_file_offset = header_file_offset + 32 + ordinal * 5
                raw_stub = data[stub_file_offset:stub_file_offset + 5]
                if raw_stub[:2] != b"\xcd\x3f":
                    raise ValueError(f"overlay metadata record {index} entry {ordinal} lacks INT 3F stub opcode")
                target_code_offset = struct.unpack_from("<H", raw_stub, 2)[0]
                if target_code_offset >= code_size:
                    raise ValueError(f"overlay metadata record {index} entry {ordinal} target is outside code body")
                stubs.append({
                    "ordinal": ordinal,
                    "file_offset": stub_file_offset,
                    "bytes_hex": raw_stub.hex(),
                    "target_code_offset": target_code_offset,
                    "post_interrupt_bytes_hex": raw_stub[2:].hex(),
                })
            entry["overlay_metadata"] = {
                "segment_paragraph": segment,
                "stub_segment_file_range": [header_file_offset, stub_end],
                "stub_pre_entry_bytes_file_range": [header_file_offset + 16, header_file_offset + 32],
                "stub_pre_entry_bytes_hex": data[header_file_offset + 16:header_file_offset + 32].hex(),
                "mutable_overlay_segment_slot_file_offset": header_file_offset + 16,
                "mutable_overlay_segment_slot_initial_value": u16(data, header_file_offset + 16),
                "stub_size": stub_size,
                "header_file_offset": header_file_offset,
                "header_magic": "CD3F",
                "body_offset_in_fbov_payload": body_offset,
                "code_size": code_size,
                "relocation_size_bytes": relocation_size,
                "entry_count": entry_count,
                "word3_raw": group,
                "code_file_range": [code_file_offset, relocation_file_offset],
                "relocation_table_file_range": [relocation_file_offset, relocation_file_offset + relocation_size],
                "body_file_range": [code_file_offset, payload_start + body_end_offset],
                "relocation_offsets_in_code": relocation_offsets,
                "dispatch_stubs": stubs,
            }
            overlay_records.append({
                "directory_index": index,
                "body_offset": body_offset,
                "body_end_offset": body_end_offset,
            })
        directory.append(entry)

    sorted_overlay_records = sorted(overlay_records, key=lambda r: (r["body_offset"], r["body_end_offset"]))
    for previous, current in zip(sorted_overlay_records, sorted_overlay_records[1:]):
        if previous["body_end_offset"] > current["body_offset"]:
            raise ValueError("overlay payload body extents overlap")

    return {
        "format": "dune2_mz_fbov_structure_v1",
        "full_executable_proven": False,
        "source_sha256": {
            "tools/dune2_structure.py": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        },
        "input": {
            "size": len(data),
            "sha256": digest,
            "pinned_sha256": EXPECTED_SHA256,
        },
        "mz": {
            "signature": "MZ",
            "last_page_bytes": last_page_bytes,
            "pages": pages,
            "file_end": mz_file_end,
            "header_paragraphs": header_paragraphs,
            "header_size": header_size,
            "resident_image_file_range": [header_size, mz_file_end],
            "resident_image_size": load_image_size,
            "relocation_count": relocation_count,
            "relocation_table_file_offset": reloc_start,
            "relocation_table_file_range": [reloc_start, reloc_end],
            "uninterpreted_header_extension_file_range": [28, reloc_start],
            "uninterpreted_header_extension_hex": data[28:reloc_start].hex(),
            "minalloc": minalloc,
            "maxalloc": maxalloc,
            "ss": ss,
            "sp": sp,
            "checksum": checksum,
            "ip": ip,
            "cs": cs,
            "overlay_number": overlay_number,
            "relocations": relocations,
        },
        "fbov": {
            "magic": "FBOV",
            "header_file_offset": mz_file_end,
            "header_size": FBOV_HEADER_SIZE,
            "header_words": [u16(data, mz_file_end + i * 2) for i in range(8)],
            "trailing_payload_file_range": [payload_start, len(data)],
            "trailing_payload_size": fbov_size,
            "directory_file_offset": directory_file_offset,
            "directory_load_image_offset": directory_file_offset - header_size,
            "directory_count": directory_count,
            "directory_entry_size": FBOV_ENTRY_SIZE,
            "directory_file_range": [directory_file_offset, directory_end],
            "directory_entries": directory,
            "directory_entries_kind3_are": "records with a resident CD3F header, code body, relocation-offset list, and INT 3F stub array",
            "unclassified_directory_records_preserved_raw": True,
            "overlay_segment_count": len(overlay_records),
            "overlay_payload_file_range": [payload_start, len(data)],
        },
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("executable", nargs="?", type=reference_file, default=DEFAULT)
    ap.add_argument("--output", type=Path, default=ROOT / "build/dune2/structure.json")
    args = ap.parse_args()
    try:
        report = parse(args.executable.read_bytes())
        try:
            report["input"]["path"] = str(args.executable.relative_to(ROOT))
        except ValueError:
            report["input"]["path"] = str(args.executable)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError) as exc:
        print(f"dune2_structure: {exc}", file=sys.stderr)
        return 2
    print(f"Parsed {report['input']['size']} bytes; MZ resident end 0x{report['mz']['file_end']:x}; "
          f"{report['mz']['relocation_count']} MZ relocations; "
          f"{report['fbov']['directory_count']} FBOV records")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
