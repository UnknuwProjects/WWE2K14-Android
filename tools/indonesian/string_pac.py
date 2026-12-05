# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
"""Independent reader for WWE 2K14 string.pac (and repacked variants).

Written from the on-disk format, cross-checked against the repo's own
readers (src/importer/pack_io.h ReadPac/ReadPach/Decode, src/assets/pac.h,
src/renderer_scene/ui_assets.cpp LoadStrings) -- read only, never run.

Format, as measured from game_data/extracted/pac/string.pac:
  EPAC container, 0x4000-byte header. Directory at 0x800: one 12-byte
  header ("SDB ", LE16 word count, LE16 kind, LE32 0) then 12-byte rows:
  char[4] name, LE32 start (2 KB sectors from 0x4000), LE32 size
  (256-byte units). A row named "TIME" closes the directory.
  Each entry is a PACH: "PACH", LE32 count, count x (LE32 id, LE32
  offset, LE32 size), leaf data at 8 + 12*count + offset, leaves padded
  to 4-byte boundaries.
  Each leaf is a ZLIB block: "ZLIB", LE32 version (0x1230 in the string
  pacs), LE32 packed size, LE32 expanded size, then the zlib stream.
  A decoded leaf is one string table: u32 0, u32 COUNT, COUNT x
  (u32 offset, u32 length, u32 text id), then UTF-8 strings. The length
  counts the trailing NUL.

Standard library only.
"""

import struct
import zlib

HEADER_SIZE = 0x4000
SECTOR = 0x800
DIR_OFFSET = 0x800
ROW_SIZE = 12
ZLIB_VERSION = 0x1230

SHIPPED_SLOTS = (0, 2, 3, 4, 5)  # EN, IT, FR, DE, ES: the five languages the game ships
ALL_SLOTS = tuple(range(9))
GROUPS = (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 50)
NAME_GROUP = 50


class PacError(ValueError):
    pass


def _u32(buf, off):
    return struct.unpack_from("<I", buf, off)[0]


def _u16(buf, off):
    return struct.unpack_from("<H", buf, off)[0]


class DirRow:
    """One EPAC directory row: name, sector start, size in 256-byte units."""

    def __init__(self, name, sector, units):
        self.name = name  # 4 raw bytes
        self.sector = sector
        self.units = units

    @property
    def offset(self):
        return HEADER_SIZE + self.sector * SECTOR

    @property
    def size(self):
        return self.units * 256

    def __repr__(self):
        return "DirRow(%r, sector=%d, units=%d)" % (self.name, self.sector, self.units)


def read_directory(data):
    """Parse the EPAC header. Returns (rows, dir_bytes, data_size, version).

    rows are in file order and include the closing TIME row. Raises
    PacError on anything that does not look like this pac's directory.
    """
    if len(data) < HEADER_SIZE or data[:4] != b"EPAC":
        raise PacError("not an EPAC file")
    dir_bytes = _u32(data, 4)
    data_size = _u32(data, 8)
    version = _u32(data, 12)
    if data[DIR_OFFSET:DIR_OFFSET + 4] != b"SDB ":
        raise PacError("no SDB directory at 0x800")
    words = _u16(data, DIR_OFFSET + 4)
    kind = _u16(data, DIR_OFFSET + 6)
    if kind != 0:
        raise PacError("unexpected SDB directory kind %d" % kind)
    if words * 4 != dir_bytes - 12:
        raise PacError("directory word count %d disagrees with dir_bytes %d" % (words, dir_bytes))
    n_rows = words * 4 // ROW_SIZE
    rows = []
    for i in range(n_rows):
        off = DIR_OFFSET + 12 + i * ROW_SIZE
        name = bytes(data[off:off + 4])
        sector = _u32(data, off + 4)
        units = _u32(data, off + 8)
        rows.append(DirRow(name, sector, units))
        if name == b"TIME":
            break
    else:
        raise PacError("directory has no TIME row")
    return rows, dir_bytes, data_size, version


def read_entries(data, rows):
    """Map entry name -> raw PACH bytes, from directory rows (TIME excluded)."""
    entries = {}
    for row in rows:
        if row.name == b"TIME":
            continue
        name = row.name.decode("ascii")
        if name in entries:
            raise PacError("duplicate directory entry %r" % name)
        if row.offset + row.size > len(data):
            raise PacError("entry %r runs past the file" % name)
        entries[name] = bytes(data[row.offset:row.offset + row.size])
    return entries


def parse_pach(blob):
    """Split a PACH blob into (leaf id, leaf bytes) pairs, in stored order."""
    if len(blob) < 8 or blob[:4] != b"PACH":
        raise PacError("not a PACH")
    count = _u32(blob, 4)
    if count > 200000 or 8 + 12 * count > len(blob):
        raise PacError("PACH claims %d leaves" % count)
    first = 8 + 12 * count
    leaves = []
    for i in range(count):
        leaf_id = _u32(blob, 8 + 12 * i)
        off = first + _u32(blob, 8 + 12 * i + 4)
        size = _u32(blob, 8 + 12 * i + 8)
        if off + size > len(blob):
            raise PacError("PACH leaf %d runs past the archive" % leaf_id)
        leaves.append((leaf_id, bytes(blob[off:off + size])))
    return leaves


def decode_leaf(raw):
    """Decode one leaf by its tag. ZLIB leaves carry a 16-byte head."""
    if len(raw) >= 16 and raw[:4] == b"ZLIB":
        version = _u32(raw, 4)
        packed = _u32(raw, 8)
        full = _u32(raw, 12)
        if version != ZLIB_VERSION:
            raise PacError("ZLIB leaf version 0x%x, expected 0x%x" % (version, ZLIB_VERSION))
        if full == 0 or full > (256 << 20) or packed < 2 or packed + 16 > len(raw):
            raise PacError("ZLIB leaf has impossible sizes (packed %d, full %d)" % (packed, full))
        # Raw-inflate the deflate body (skip the 2-byte zlib header), the
        # way the host reader does: a few leaves (group 14's empty table)
        # carry no Adler-32 trailer, so a strict zlib stream decode fails
        # on them while raw inflate succeeds. Trailing bytes after the
        # deflate end-of-block (the Adler, when present) are ignored.
        out = zlib.decompressobj(-15).decompress(raw[18:16 + packed])
        if len(out) != full:
            raise PacError("ZLIB leaf expanded to %d bytes, header says %d" % (len(out), full))
        return out
    if len(raw) >= 4 and raw[:4] == b"BPE ":
        raise PacError("BPE leaf: not expected in a string pac")
    return raw


def parse_table(decoded):
    """Parse one decoded string table into a list of (text id, text).

    The record length counts the trailing NUL; the returned text drops it.
    """
    if len(decoded) < 8 or _u32(decoded, 0) != 0:
        raise PacError("string table does not start with u32 0")
    count = _u32(decoded, 4)
    if count > 200000 or 8 + 12 * count > len(decoded):
        raise PacError("string table claims %d records" % count)
    records = []
    for i in range(count):
        off = _u32(decoded, 8 + 12 * i)
        length = _u32(decoded, 8 + 12 * i + 4)
        text_id = _u32(decoded, 8 + 12 * i + 8)
        if length == 0 or off + length > len(decoded):
            raise PacError("string record %d (id %d) lies outside its table" % (i, text_id))
        raw = decoded[off:off + length]
        if raw[-1:] != b"\x00":
            raise PacError("string record id %d is not NUL-terminated" % text_id)
        records.append((text_id, raw[:-1].decode("utf-8")))
    return records


class StringPac:
    """A parsed string.pac: directory rows plus every entry's tables."""

    def __init__(self, data):
        self.data = bytes(data)
        self.rows, self.dir_bytes, self.data_size, self.version = read_directory(self.data)
        self.entries = read_entries(self.data, self.rows)
        # entry name -> list of (leaf id, table records), in stored order
        self.tables = {}
        for name, blob in self.entries.items():
            entry_tables = []
            for leaf_id, raw in parse_pach(blob):
                entry_tables.append((leaf_id, parse_table(decode_leaf(raw))))
            self.tables[name] = entry_tables

    @classmethod
    def from_file(cls, path):
        with open(path, "rb") as f:
            return cls(f.read())

    def entry_names(self, group=None, slot=None):
        """Entry names "GGLL", optionally filtered by group and/or slot."""
        names = []
        for name in self.entries:
            g, s = int(name[:2]), int(name[2:])
            if group is not None and g != group:
                continue
            if slot is not None and s != slot:
                continue
            names.append(name)
        return sorted(names)

    def slot_texts(self, slot, first_hit=True):
        """id -> text for one language slot, merged over its 15 entries.

        A text id can appear in several tables of one slot; first_hit
        follows the host loader (LoadStrings): the first table in
        directory order that holds the id wins. With first_hit=False the
        last table wins instead.
        """
        merged = {}
        for name in self.entry_names(slot=slot):
            for _leaf_id, records in self.tables[name]:
                for text_id, text in records:
                    if first_hit:
                        merged.setdefault(text_id, text)
                    else:
                        merged[text_id] = text
        return merged

    def group_slot_texts(self, group, slot, first_hit=True):
        """id -> text for one group of one slot (no cross-group merge)."""
        merged = {}
        for name in self.entry_names(group=group, slot=slot):
            for _leaf_id, records in self.tables[name]:
                for text_id, text in records:
                    if first_hit:
                        merged.setdefault(text_id, text)
                    else:
                        merged[text_id] = text
        return merged

    def entry_hashes(self):
        """SHA-256 of each entry's raw bytes, for byte-identity checks."""
        import hashlib
        return {name: hashlib.sha256(blob).hexdigest() for name, blob in self.entries.items()}
