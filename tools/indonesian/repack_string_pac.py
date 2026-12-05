# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build a slot-09 (Indonesian) string.pac from a translation CSV.

Reads a string.pac and a CSV with columns (id, Indonesian), and writes a
new string.pac with fifteen extra SDB entries, "0009".."5009" (one per
group: 00-09, 11-14, 50), holding the Indonesian tables. Nothing shipped
is touched: every original entry keeps its bytes at its original offset,
the directory only gains rows, and the new PACH data is appended as new
sectors after the end of the input file.

Per group, the slot-09 table is built from that group's slot-00 table
structure: the same record order, the same text ids, the same leaf
layout. Each record takes the CSV's Indonesian text where the CSV has
one, and falls back to the English text otherwise (per id, the way
Japanese already leaves some ids in English). Group 50 holds names and
is not in the translation CSV, so its slot-09 table ends up English --
which is what the shipped languages do for names too.

The script refuses to overwrite its input, and verifies its own output
before finishing: it re-parses the output, checks every shipped entry
is byte-identical to the input, checks every slot-09 id list matches
slot 00, and checks every slot-09 string against the expected text.

Standard library only. Usage:
    python3 repack_string_pac.py --input string.pac --csv indonesian.csv \
        --output string_id.pac
"""

import argparse
import csv
import hashlib
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from string_pac import (  # noqa: E402
    StringPac, PacError, GROUPS, HEADER_SIZE, SECTOR, DIR_OFFSET, ROW_SIZE,
    ZLIB_VERSION,
)

SLOT_SOURCE = 0   # English: the structure every slot-09 table is built from
SLOT_NEW = 9      # Indonesian


def build_table(records):
    """One decoded string table: u32 0, u32 count, records, then strings.

    records is a list of (text id, text) in the order they are stored;
    strings follow the record array in that same order, each NUL
    terminated, the length counting the NUL.
    """
    header_size = 8 + 12 * len(records)
    out = bytearray()
    out += struct.pack("<II", 0, len(records))
    offset = header_size
    blobs = []
    for _text_id, text in records:
        blob = text.encode("utf-8") + b"\x00"
        blobs.append(blob)
        out += struct.pack("<III", offset, len(blob), _text_id)
        offset += len(blob)
    for blob in blobs:
        out += blob
    return bytes(out)


def build_zlib_leaf(raw):
    """A ZLIB leaf: tag, version 0x1230 (as in the shipped string pacs),
    packed size, expanded size, then the zlib stream."""
    stream = zlib.compress(raw, 9)
    return (b"ZLIB" + struct.pack("<III", ZLIB_VERSION, len(stream), len(raw))
            + stream)


def build_pach(leaves):
    """A PACH archive: header, one row per leaf, leaf data at 4-byte
    boundaries (the layout the shipped pacs use)."""
    table = bytearray()
    data = bytearray()
    for leaf_id, raw in leaves:
        offset = len(data)
        table += struct.pack("<III", leaf_id, offset, len(raw))
        data += raw
        while len(data) % 4:
            data.append(0)
    return b"PACH" + struct.pack("<I", len(leaves)) + bytes(table) + bytes(data)


def read_csv(path):
    """id -> Indonesian text. Empty text means 'not translated'."""
    translations = {}
    with open(path, "r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames is None or "id" not in reader.fieldnames \
                or "Indonesian" not in reader.fieldnames:
            raise PacError("CSV %r needs columns 'id' and 'Indonesian'" % path)
        for row in reader:
            try:
                text_id = int(row["id"])
            except (TypeError, ValueError):
                raise PacError("CSV %r has a non-integer id: %r" % (path, row.get("id")))
            if text_id in translations:
                raise PacError("CSV %r lists id %d twice" % (path, text_id))
            text = row["Indonesian"]
            if text is None:
                text = ""
            if "\x00" in text:
                raise PacError("CSV id %d: Indonesian text holds a NUL byte" % text_id)
            translations[text_id] = text
    return translations


def repack(input_path, csv_path, output_path):
    if os.path.abspath(input_path) == os.path.abspath(output_path):
        raise PacError("refusing to overwrite the input file %r" % input_path)
    if os.path.exists(output_path) and os.path.samefile(output_path, input_path):
        raise PacError("refusing to overwrite the input file %r" % input_path)

    with open(input_path, "rb") as f:
        original = f.read()
    if len(original) % SECTOR:
        raise PacError("input size %d is not a whole number of sectors" % len(original))
    pac = StringPac(original)
    translations = read_csv(csv_path)

    # Every id in the CSV must exist in the English tables; anything else
    # is a stale CSV, and silently dropping it would leave English text
    # where the translator expected Indonesian.
    known_ids = set(pac.slot_texts(SLOT_SOURCE))
    unknown = sorted(t for t in translations if t not in known_ids)
    if unknown:
        raise PacError("CSV holds %d ids that are not in the pac: %s%s"
                       % (len(unknown), unknown[:10],
                          " ..." if len(unknown) > 10 else ""))

    # Build the fifteen new PACH blobs from the slot-00 structure.
    new_entries = {}  # name -> pach bytes
    stats = {}        # group -> (records, substituted)
    for group in GROUPS:
        src_name = "%02d%02d" % (group, SLOT_SOURCE)
        new_name = "%02d%02d" % (group, SLOT_NEW)
        leaves = []
        records_total = 0
        substituted_total = 0
        for leaf_id, records in pac.tables[src_name]:
            new_records = []
            for text_id, english in records:
                indonesian = translations.get(text_id, "")
                if indonesian:
                    new_records.append((text_id, indonesian))
                    substituted_total += 1
                else:
                    new_records.append((text_id, english))
                records_total += 1
            leaves.append((leaf_id, build_zlib_leaf(build_table(new_records))))
        new_entries[new_name] = build_pach(leaves)
        stats[group] = (records_total, substituted_total)

    # Lay the new entries out after the end of the input file, each
    # padded to whole 2 KB sectors. The input's trailing stamp sector
    # (after its data area) stays exactly where it is; it just becomes
    # unreferenced gap bytes inside the enlarged data area.
    out = bytearray(original)
    rows = []  # (name, sector, units)
    cursor = len(out)
    for group in GROUPS:
        name = "%02d%02d" % (group, SLOT_NEW)
        blob = new_entries[name]
        units = (len(blob) + 255) // 256
        sector = (cursor - HEADER_SIZE) // SECTOR
        rows.append((name, sector, units))
        out += blob
        while len(out) % SECTOR:
            out.append(0)
        cursor = len(out)
    new_data_size = len(out) - HEADER_SIZE

    # Directory: insert the new rows before TIME (TIME stays last) and
    # grow the directory size fields to match.
    time_index = next(i for i, r in enumerate(pac.rows) if r.name == b"TIME")
    new_rows = list(pac.rows)
    for name, sector, units in rows:
        new_rows.insert(time_index, type(pac.rows[0])(name.encode("ascii"), sector, units))
        time_index += 1
    new_dir_bytes = 12 + ROW_SIZE * len(new_rows)
    if DIR_OFFSET + new_dir_bytes > HEADER_SIZE:
        raise PacError("directory would overflow the 0x4000 header")
    struct.pack_into("<I", out, 4, new_dir_bytes)
    struct.pack_into("<I", out, 8, new_data_size)
    struct.pack_into("<H", out, DIR_OFFSET + 4, (new_dir_bytes - 12) // 4)
    pos = DIR_OFFSET + 12
    for row in new_rows:
        out[pos:pos + 4] = row.name
        struct.pack_into("<II", out, pos + 4, row.sector, row.units)
        pos += ROW_SIZE

    with open(output_path, "wb") as f:
        f.write(out)

    verify(input_path, original, output_path, bytes(out), translations, stats)
    return stats, len(out)


def verify(input_path, original, output_path, out_bytes, translations, stats):
    """Re-parse the output and check everything the repack promises."""
    problems = []
    in_pac = StringPac(original)
    out_pac = StringPac(out_bytes)

    # Shipped entries: same bytes, same directory rows.
    for name, blob in in_pac.entries.items():
        if out_pac.entries.get(name) != blob:
            problems.append("shipped entry %s changed" % name)
    in_rows = [(r.name, r.sector, r.units) for r in in_pac.rows]
    out_rows = [(r.name, r.sector, r.units) for r in out_pac.rows]
    for row in in_rows:
        if row not in out_rows:
            problems.append("directory row %r moved or changed" % (row,))
    if out_pac.rows[-1].name != b"TIME":
        problems.append("TIME is no longer the last directory row")
    if len(out_pac.rows) != len(in_pac.rows) + len(GROUPS):
        problems.append("directory row count %d, expected %d"
                        % (len(out_pac.rows), len(in_pac.rows) + len(GROUPS)))

    # Slot 09: same ids in the same order, same leaf layout, and the
    # text of every record is the CSV value or the English fallback.
    for group in GROUPS:
        src = "%02d%02d" % (group, SLOT_SOURCE)
        new = "%02d%02d" % (group, SLOT_NEW)
        if new not in out_pac.tables:
            problems.append("missing new entry %s" % new)
            continue
        src_leaves = pac_tables(in_pac, src)
        new_leaves = pac_tables(out_pac, new)
        if [lid for lid, _ in src_leaves] != [lid for lid, _ in new_leaves]:
            problems.append("entry %s leaf layout differs from %s" % (new, src))
            continue
        for (src_lid, src_recs), (_new_lid, new_recs) in zip(src_leaves, new_leaves):
            if [t for t, _ in src_recs] != [t for t, _ in new_recs]:
                problems.append("entry %s leaf %d id list differs from %s"
                                % (new, src_lid, src))
                continue
            for (text_id, english), (_tid, got) in zip(src_recs, new_recs):
                want = translations.get(text_id, "") or english
                if got != want:
                    problems.append("entry %s id %d: got %r, want %r"
                                    % (new, text_id, got[:40], want[:40]))
                    break
    if problems:
        raise PacError("output verification failed:\n  " + "\n  ".join(problems[:20]))


def pac_tables(pac, name):
    return pac.tables[name]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--input", required=True, help="source string.pac (never modified)")
    ap.add_argument("--csv", required=True, help="CSV with columns id, Indonesian")
    ap.add_argument("--output", required=True, help="repacked string.pac to write")
    args = ap.parse_args(argv)
    try:
        stats, size = repack(args.input, args.csv, args.output)
    except (PacError, OSError, ValueError, csv.Error, zlib.error) as e:
        print("repack_string_pac: error: %s" % e, file=sys.stderr)
        return 1
    total_records = sum(r for r, _ in stats.values())
    total_sub = sum(s for _, s in stats.values())
    print("repacked %s -> %s" % (args.input, args.output))
    print("entries added: %d (%s)" % (len(GROUPS),
          ", ".join("%02d09" % g for g in GROUPS)))
    for group in GROUPS:
        records, substituted = stats[group]
        print("  group %02d: %5d records, %5d from the CSV" % (group, records, substituted))
    print("total: %d records, %d substituted, %d fell back to English"
          % (total_records, total_sub, total_records - total_sub))
    print("output size: %d bytes (%d sectors)" % (size, size // SECTOR))
    print("verification: shipped entries byte-identical, slot-09 ids match "
          "slot 00, every slot-09 string matches the CSV or its English fallback")
    return 0


if __name__ == "__main__":
    sys.exit(main())
