# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
#!/usr/bin/env python3
"""Repack evtdata.pac for the WWE 2K14 Indonesian CSDT captions (Phase 2).

Builds a RAW (uncompressed) EPAC repack of pac/evt/evtdata.pac. Never
touches game_data/extracted/pac/evt/evtdata.pac (it is only read); the
repack is written to --out.

Two modes:

  indonesian  Add six new caption tables N000..N005 (letter N, eras 0-5)
              holding the Indonesian captions from
              work/indonesian-csdt-translation.csv. Every other directory
              entry is byte-identical to the stock file: the new tables
              fill six of the 88 blank directory rows (indices 44-49),
              the directory count stays 132, the EPAC header +4 stays
              0x21C, only +8 (file size) grows. New blobs are appended
              at the first free 2 KB sector (575), sector-aligned, the
              same way the stock entries are laid out.

  marker      Probe repack: rebuild the U005 table with key 10's text
              replaced by "PROBE U005 MARKER" (everything else identical)
              and repoint the U005 directory row at the new blob. Used to
              prove, on a run, whether the game's CSDT reader accepts a
              raw (non-XCTD) EPAC at all, and that U is the English
              letter. The old U005 sectors stay in the file, unreferenced.

Record format (verified against all 42 stock tables):
  key u32 +0, 4 bytes verbatim +4, start u16 +8, end u16 +10,
  byte length u16 +12, flag u16 +14, then the text field: one display
  line per (line + \\x00\\x00), the whole field NUL-padded to a multiple
  of 4; an empty record's field is 4 NUL bytes. The record chain ends
  with a 4-byte 0xFFFFFFFF terminator. The N tables copy key, +4, start,
  end and flag from the matching U-era record and only replace the text.

Leaf encoding: the stock file's leaves are all BPE ('BPE ' tag). This
script writes BPE leaves with an all-literal identity table (no pair
compression): each block is an explicit 256-entry identity table
(count 0x7F + bytes 0x00..0x7F, count 0x7F + bytes 0x80..0xFF), a u16
token count and that many literal bytes. Blocks hold at most 65,535
tokens. The leaf header mirrors stock: 'BPE ', u32 256, u32
(leaf length - 16), u32 decoded length. The encoder is verified by
round-tripping through the BPE decoder that was itself verified against
all 53 stock leaves, and by re-parsing the repacked file with the
independent CSDT reader.

Caveats (see work/indonesian-phase2-csdt.md): whether the game's own
CSDT reader accepts a raw EPAC, and which letter the game loads for a
language, are NOT provable offline. These repacks are probe material
for a run; they are not claimed to work in-game until the probe proves
it. No host hook is written here because no hook point for redirecting
the caption letter has been proven.

Stdlib only. Read-only on game data; writes only to --out.
"""
import argparse
import csv
import json
import os
import struct
import sys

# The BPE decoder lives in the repo's own wm30 tooling (tools/wm30/pac.py);
# it used to be imported from a scratch module in /tmp, which a VM
# replacement wiped. The round-trip assertion in main() proves the
# substitution every run.
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'wm30'))
import pac as _wm30_pac  # noqa: E402
bpe_decode, walk = _wm30_pac.bpe_decode, _wm30_pac.walk

# Defaults are paths under this repo (the extracted disc and the CSDT
# translation CSV); override with --epac / --csv on another machine.
_REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EPAC = os.path.join(_REPO_ROOT, 'game_data', 'extracted', 'pac', 'evt', 'evtdata.pac')
CSV = os.path.join(_REPO_ROOT, 'work', 'indonesian-csdt-translation.csv')
DIR_COUNT_OFF = 0x804
DIR_OFF = 0x80C
DATA_OFF = 0x4000
SECTOR = 0x800
UNIT = 256


# ---------------------------------------------------------------- BPE encoder
def bpe_encode_literal(decoded):
    """Encode bytes as BPE leaves with an all-literal identity table."""
    blocks = bytearray()
    pos = 0
    while pos < len(decoded):
        chunk = decoded[pos:pos + 65535]
        pos += len(chunk)
        # identity table: two runs of 128 literal entries each
        blocks.append(0x7F)
        blocks.extend(range(0x00, 0x80))
        blocks.append(0x7F)
        blocks.extend(range(0x80, 0x100))
        blocks.extend(struct.pack('<H', len(chunk)))
        blocks.extend(chunk)
    leaf = bytearray()
    leaf.extend(b'BPE ')
    leaf.extend(struct.pack('<III', 256, 16 + len(blocks) - 16, len(decoded)))
    leaf.extend(blocks)
    return bytes(leaf)


def pach_wrap(leaf):
    """One-leaf PACH, padded with NULs to a multiple of 256 bytes."""
    blob = bytearray()
    blob.extend(b'PACH')
    blob.extend(struct.pack('<I', 1))
    blob.extend(struct.pack('<III', 0, 0, len(leaf)))
    blob.extend(leaf)
    blob.extend(b'\x00' * ((-len(blob)) % UNIT))
    return bytes(blob)


# ---------------------------------------------------------------- record blobs
def rebuild_field(lines):
    field = b''.join(x + b'\x00\x00' for x in lines) if lines else b'\x00\x00'
    field += b'\x00' * ((-len(field)) % 4)
    return field


def parse_records(dec):
    out = []
    p = 0
    while p + 16 <= len(dec):
        key = struct.unpack_from('<I', dec, p)[0]
        if key == 0xFFFFFFFF:
            break
        f4 = struct.unpack_from('<I', dec, p + 4)[0]
        st, en, ln, fl = struct.unpack_from('<4H', dec, p + 8)
        raw = dec[p + 16:p + 16 + ln]
        lines = [x for x in raw.split(b'\x00') if x]
        out.append({'key': key, 'f4': f4, 'start': st, 'end': en,
                    'len': ln, 'flag': fl, 'raw': raw, 'lines': lines})
        p += 16 + ln
    return out


def build_blob(u_recs, texts):
    """Build a caption-table blob from the U-era records, swapping text.

    texts: {key: [line bytes]}; the header record (key 0) is copied
    verbatim. Every other record keeps key, +4, start, end, flag.
    """
    out = bytearray()
    for r in u_recs:
        if r['key'] == 0:
            out.extend(struct.pack('<II', 0, r['f4']))
            out.extend(struct.pack('<4H', r['start'], r['end'], r['len'], r['flag']))
            out.extend(r['raw'])
            continue
        lines = texts[r['key']]
        field = rebuild_field(lines)
        out.extend(struct.pack('<II', r['key'], r['f4']))
        out.extend(struct.pack('<4H', r['start'], r['end'], len(field), r['flag']))
        out.extend(field)
    out.extend(struct.pack('<I', 0xFFFFFFFF))
    return bytes(out)


# ---------------------------------------------------------------- EPAC helpers
def load_epac(path):
    data = bytearray(open(path, 'rb').read())
    count = struct.unpack_from('<I', data, DIR_COUNT_OFF)[0]
    entries = []
    for k in range(count):
        o = DIR_OFF + 12 * k
        name = bytes(data[o:o + 4])
        st, sz = struct.unpack_from('<II', data, o + 4)
        entries.append([name, st, sz])
    return data, entries


def entry_blob(data, entries, name):
    for nm, st, sz in entries:
        if nm == name:
            return bytes(data[DATA_OFF + st * SECTOR:
                              DATA_OFF + st * SECTOR + sz * UNIT])
    raise KeyError(name)


def verify_blob(blob, want_lines):
    """Decode a freshly built blob and check it parses to want_lines."""
    leaves = list(walk(blob))
    assert len(leaves) == 1, leaves
    dec = leaves[0][1]
    recs = parse_records(dec)
    got = {r['key']: [x.decode('utf-8') for x in r['lines']]
           for r in recs if r['key'] != 0}
    assert got == want_lines, (
        'blob mismatch: %d keys, first diff: %s' % (
            len(got),
            next((k for k in want_lines if got.get(k) != want_lines[k]), None)))
    return len(recs)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', choices=['indonesian', 'marker'])
    ap.add_argument('--epac', default=EPAC)
    ap.add_argument('--csv', default=CSV)
    ap.add_argument('--out', required=True)
    args = ap.parse_args()

    data, entries = load_epac(args.epac)
    count = len(entries)
    assert count == 132, count
    assert struct.unpack_from('<I', data, 4)[0] == 0x21C
    # +8 is the data-region size: the end sector of the last directory
    # entry x 2048. (Verified: K005 ends at sector 574, +8 = 574*2048.
    # It is NOT the file size: the file has one more 2 KB sector after
    # it, a build trailer - 'EOP5/plugin version 1.01' plus a build
    # machine IP stamp - which no directory entry references.)
    last_end = max(st + (sz * UNIT + SECTOR - 1) // SECTOR
                   for nm, st, sz in entries if sz)
    assert struct.unpack_from('<I', data, 8)[0] == last_end * SECTOR, (
        struct.unpack_from('<I', data, 8)[0], last_end)
    trailer = bytes(data[DATA_OFF + last_end * SECTOR:
                         DATA_OFF + (last_end + 1) * SECTOR])
    assert len(trailer) == SECTOR and trailer.startswith(b'EOP5/'), trailer[:24]
    print('stock: last entry ends sector %d, trailer at sector %d (%d bytes)'
          % (last_end, last_end, len(trailer)))

    # stock U tables, parsed once
    u_tables = {}
    for era in range(6):
        blob = entry_blob(data, entries, ('U%03d' % era).encode())
        dec = list(walk(blob))[0][1]
        u_tables[era] = parse_records(dec)

    # sanity: the literal BPE encoder round-trips the stock U005 blob
    stock_dec = list(walk(entry_blob(data, entries, b'U005')))[0][1]
    assert bpe_decode(bpe_encode_literal(stock_dec)) == stock_dec
    print('encoder round-trip on stock U005 decoded blob: OK (%d bytes)'
          % len(stock_dec))

    new_data = bytearray(data)
    # New blobs go after the stock trailer (sector 575); the trailer is
    # moved to the end of the new file, keeping its role as the final
    # block after the last entry.
    sector = last_end + 1
    print('first free sector:', sector)

    def place(packed):
        """Write a blob at the current sector, sector-aligned."""
        nonlocal sector
        start = DATA_OFF + sector * SECTOR
        end = start + len(packed)
        if len(new_data) < end:
            new_data.extend(b'\x00' * (end - len(new_data)))
        new_data[start:end] = packed
        nsec = (len(packed) + SECTOR - 1) // SECTOR
        first, sector = sector, sector + nsec
        return first, nsec

    # The stock trailer moves to the end of the new file; zero its old
    # spot so no stale build stamp sits between the entries.
    new_data[DATA_OFF + last_end * SECTOR:
             DATA_OFF + (last_end + 1) * SECTOR] = b'\x00' * SECTOR

    if args.mode == 'indonesian':
        texts = {}
        for r in csv.DictReader(open(args.csv, encoding='utf-8')):
            texts[int(r['key'])] = [x.encode('utf-8')
                                    for x in r['Indonesian'].split('\n')]
        assert len(texts) == 1981, len(texts)
        # blank directory rows to fill
        blank = [i for i, (nm, st, sz) in enumerate(entries)
                 if nm == b'\x00\x00\x00\x00' and st == 0 and sz == 0]
        assert len(blank) >= 6, len(blank)
        for era in range(6):
            want = {r['key']: [x.decode('utf-8') for x in texts[r['key']]]
                    for r in u_tables[era] if r['key'] != 0}
            blob = build_blob(u_tables[era], {r['key']: texts[r['key']]
                                              for r in u_tables[era]
                                              if r['key'] != 0})
            packed = pach_wrap(bpe_encode_literal(blob))
            nrec = verify_blob(packed, want)
            first, nsec = place(packed)
            row = blank[era]
            name = ('N%03d' % era).encode()
            entries[row] = [name, first, (len(packed) + UNIT - 1) // UNIT]
            print('N%03d: %d records, blob %d bytes, sectors %d-%d, dir row %d'
                  % (era, nrec, len(packed), first, first + nsec - 1, row))
        # directory rows; count and +4 unchanged; +8 = new data-region
        # size (last entry end sector x 2048); trailer to the new end.
        for i, (nm, st, sz) in enumerate(entries):
            o = DIR_OFF + 12 * i
            new_data[o:o + 4] = nm
            struct.pack_into('<II', new_data, o + 4, st, sz)
        struct.pack_into('<I', new_data, 8, sector * SECTOR)
        end = DATA_OFF + sector * SECTOR
        if len(new_data) < end + SECTOR:
            new_data.extend(b'\x00' * (end + SECTOR - len(new_data)))
        else:
            del new_data[end + SECTOR:]
        new_data[end:end + SECTOR] = trailer
        print('new file size: %d bytes (stock %d), +8 = %d'
              % (len(new_data), len(data), sector * SECTOR))

    else:  # marker
        u5 = u_tables[5]
        texts = {r['key']: r['lines'] for r in u5 if r['key'] != 0}
        assert texts[10] == [b'It all began on March 31st, 1985. One man had '
                             b'a vision. It began here.'], texts[10]
        texts[10] = [b'PROBE U005 MARKER']
        blob = build_blob(u5, texts)
        want = {k: [x.decode('utf-8') for x in v] for k, v in texts.items()}
        packed = pach_wrap(bpe_encode_literal(blob))
        verify_blob(packed, want)
        first, nsec = place(packed)
        for i, (nm, st, sz) in enumerate(entries):
            if nm == b'U005':
                entries[i] = [nm, first, (len(packed) + UNIT - 1) // UNIT]
                print('U005 repointed: sectors %d-%d (stock was %d, %d units)'
                      % (first, first + nsec - 1, st, sz))
                break
        for i, (nm, st, sz) in enumerate(entries):
            o = DIR_OFF + 12 * i
            new_data[o:o + 4] = nm
            struct.pack_into('<II', new_data, o + 4, st, sz)
        struct.pack_into('<I', new_data, 8, sector * SECTOR)
        end = DATA_OFF + sector * SECTOR
        if len(new_data) < end + SECTOR:
            new_data.extend(b'\x00' * (end + SECTOR - len(new_data)))
        else:
            del new_data[end + SECTOR:]
        new_data[end:end + SECTOR] = trailer
        print('new file size: %d bytes (stock %d), +8 = %d'
              % (len(new_data), len(data), sector * SECTOR))

    open(args.out, 'wb').write(new_data)
    print('wrote', args.out)


if __name__ == '__main__':
    main()
