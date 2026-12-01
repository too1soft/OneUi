#!/usr/bin/env python3
"""Create a deterministic C++ source file for a zlib-compressed binary."""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import struct
import zlib


def filter_icu_common_data(data: bytes) -> bytes:
    """Retain only ICU tables required by SkUnicode / SkParagraph text layout.

    Keeps core Unicode properties (*.icu, *.nrm, *.cfu), all break iterators
    including CJK dictionary (brkitr/*), and root/CJK/English locale metadata,
    while dropping unused collation, currency, timezone, unit, region, language
    display names, and legacy codepage converters.
    """
    if len(data) < 32 or data[2:4] != b"\xda\x27":
        raise ValueError("Input is not a valid ICU common data package (.dat)")
    header_size = struct.unpack_from("<H", data, 0)[0]
    toc_offset = header_size
    count = struct.unpack_from("<I", data, toc_offset)[0]
    raw_entries = []
    for index in range(count):
        name_off, data_off = struct.unpack_from("<II", data, toc_offset + 4 + index * 8)
        abs_name = toc_offset + name_off
        end_name = data.index(b"\x00", abs_name)
        name = data[abs_name:end_name].decode("ascii")
        raw_entries.append((name, toc_offset + data_off))

    # Determine each entry's byte span from sorted physical offsets.
    by_offset = sorted(raw_entries, key=lambda item: item[1])
    spans = {}
    for index, (name, offset) in enumerate(by_offset):
        end = by_offset[index + 1][1] if index + 1 < len(by_offset) else len(data)
        spans[name] = data[offset:end]

    def keep(name: str) -> bool:
        rel = name.split("/", 1)[1] if "/" in name else name
        if rel.startswith("brkitr/"):
            # Drop unused Southeast Asian dictionary break tables while keeping
            # cjdict.dict (CJK word/phrase breaking) and all standard .brk rules.
            if rel in {
                "brkitr/burmesedict.dict",
                "brkitr/thaidict.dict",
                "brkitr/khmerdict.dict",
                "brkitr/laodict.dict",
            }:
                return False
            return True
        if "/" in rel:
            # Drop coll/, curr/, zone/, lang/, region/, unit/, rbnf/, translit/.
            return False
        if rel.endswith((".icu", ".nrm")):
            return True
        if rel in {
            "root.res",
            "pool.res",
            "res_index.res",
            "likelySubtags.res",
            "en.res",
            "en_US.res",
            "zh.res",
            "zh_Hans.res",
            "zh_Hant.res",
            "ja.res",
            "ko.res",
        }:
            return True
        return False

    # ICU binary-searches the TOC by ASCII entry name, so keep names sorted.
    kept_names = sorted(name for name, _ in raw_entries if keep(name))
    if not kept_names:
        raise ValueError("ICU filter produced an empty package")

    header = data[:header_size]
    new_count = len(kept_names)
    toc_table_size = 4 + new_count * 8
    names_blob = bytearray()
    name_offsets = []
    for name in kept_names:
        name_offsets.append(toc_table_size + len(names_blob))
        names_blob.extend(name.encode("ascii") + b"\x00")

    # Align payload start to 16 bytes relative to TOC start (ICU UData requirement).
    payload_start = (toc_table_size + len(names_blob) + 15) & ~15
    names_pad = b"\x00" * (payload_start - (toc_table_size + len(names_blob)))

    payload_blob = bytearray()
    data_offsets = []
    for name in kept_names:
        chunk = spans[name]
        data_offsets.append(payload_start + len(payload_blob))
        payload_blob.extend(chunk)
        rem = len(chunk) & 15
        if rem:
            payload_blob.extend(b"\x00" * (16 - rem))

    toc = bytearray()
    toc.extend(struct.pack("<I", new_count))
    for name_off, data_off in zip(name_offsets, data_offsets):
        toc.extend(struct.pack("<II", name_off, data_off))

    return bytes(header) + bytes(toc) + bytes(names_blob) + names_pad + bytes(payload_blob)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--symbol", required=True)
    parser.add_argument(
        "--icu-filter",
        choices=("none", "skunicode-text"),
        default="none",
    )
    args = parser.parse_args()

    source = Path(args.input).read_bytes()
    if args.icu_filter == "skunicode-text":
        source = filter_icu_common_data(source)
    compressed = zlib.compress(source, level=9)
    digest = hashlib.sha256(source).digest()
    symbol = args.symbol

    def bytes_literal(data: bytes) -> str:
        rows = []
        for offset in range(0, len(data), 16):
            rows.append("    " + ", ".join(f"0x{value:02x}" for value in data[offset : offset + 16]) + ",")
        return "\n".join(rows)

    output = (
        "#include <cstddef>\n\n"
        f"alignas(16) extern const unsigned char {symbol}Compressed[] = {{\n"
        f"{bytes_literal(compressed)}\n"
        "};\n"
        f"extern const std::size_t {symbol}CompressedSize = sizeof({symbol}Compressed);\n"
        f"extern const std::size_t {symbol}OriginalSize = {len(source)}u;\n"
        f"extern const unsigned char {symbol}Sha256[32] = {{\n"
        f"{bytes_literal(digest)}\n"
        "};\n"
    )
    destination = Path(args.output)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write(output)


if __name__ == "__main__":
    main()
