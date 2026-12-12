#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
"""Generate the deterministic FAT16 image used by the integration tests.

The image is a 4 MiB MBR disk with one 3 MiB FAT16 partition.  It contains:
  * an in-use file (KEEP.TXT)
  * a deleted short-name file (DELETED.TXT -> recovered as _ELETED.TXT)
  * a deleted file in a subdirectory (SUB\\INNER.TXT)
  * an in-use subdirectory (SUB)
  * a PDF and a JPEG in free clusters for carving tests

Run from the repository root:

    python tests/images/make_fixtures.py

The output is small, deterministic, and contains no data from a real disk.
"""

from __future__ import annotations

import hashlib
import struct
from pathlib import Path

SECTOR = 512
DISK_SECTORS = 8192
PART_START = 2048
PART_SECTORS = 6144
SPC = 1
RESERVED = 1
FATS = 2
ROOT_ENTRIES = 512
FAT_SIZE = 24
ROOT_SECTORS = (ROOT_ENTRIES * 32 + SECTOR - 1) // SECTOR
FIRST_DATA = RESERVED + FATS * FAT_SIZE + ROOT_SECTORS  # 81

FAT_START = PART_START + RESERVED
ROOT_START = PART_START + RESERVED + FATS * FAT_SIZE
DATA_START = PART_START + FIRST_DATA

CLUSTER_KEEP = 2
CLUSTER_SUB = 3
CLUSTER_DELETED = 4
CLUSTER_DELETED_LONG = 5
CLUSTER_INNER = 6
CLUSTER_CARVE = 7


def cluster_offset(cluster: int) -> int:
    return DATA_START * SECTOR + (cluster - 2) * SECTOR


def put_short(entry: bytearray, name: str, attr: int, cluster: int, size: int) -> None:
    assert len(name) == 11
    entry[0:11] = name.encode("ascii")
    entry[11] = attr
    struct.pack_into("<H", entry, 26, cluster)
    struct.pack_into("<I", entry, 28, size)


def deleted_entry(name: str, attr: int, cluster: int, size: int) -> bytearray:
    entry = bytearray(32)
    put_short(entry, name, attr, cluster, size)
    entry[0] = 0xE5
    return entry


# ---------------------------------------------------------------------------
# NTFS fixture
# ---------------------------------------------------------------------------
NTFS_SECTOR = 512
NTFS_SPC = 8
NTFS_CLUSTER = NTFS_SECTOR * NTFS_SPC
NTFS_TOTAL_SECTORS = 2048  # 1 MiB, 256 clusters
NTFS_MFT_LCN = 4
NTFS_RECORD_SIZE = 1024
NTFS_RECORD_COUNT = 32
NTFS_DATA_LCN = 20


def _align8(value: int) -> int:
    return (value + 7) & ~7


def _ntfs_record(index: int, name: str | None, parent: int, in_use: bool,
                 directory: bool, data_runs: bytes | None, data_size: int) -> bytearray:
    record = bytearray(NTFS_RECORD_SIZE)
    struct.pack_into("<I", record, 0, 0x454C4946)  # FILE
    struct.pack_into("<H", record, 0x04, 0x30)  # USA offset
    struct.pack_into("<H", record, 0x06, NTFS_RECORD_SIZE // NTFS_SECTOR + 1)
    struct.pack_into("<H", record, 0x10, 1)  # sequence
    struct.pack_into("<H", record, 0x12, 1)  # link count
    struct.pack_into("<H", record, 0x14, 0x38)  # attributes offset
    flags = 0
    if in_use:
        flags |= 0x0001
    if directory:
        flags |= 0x0002
    struct.pack_into("<H", record, 0x16, flags)
    struct.pack_into("<I", record, 0x2C, index)

    position = 0x38
    if name is not None:
        encoded = name.encode("utf-16le")
        value_length = 66 + len(encoded)
        attribute_length = _align8(24 + value_length)
        struct.pack_into("<III", record, position, 0x30, attribute_length, 0)
        struct.pack_into("<H", record, position + 0x0E, 1)
        struct.pack_into("<I", record, position + 0x10, value_length)
        struct.pack_into("<H", record, position + 0x14, 24)
        struct.pack_into("<Q", record, position + 24, parent | (1 << 48))
        struct.pack_into("<Q", record, position + 24 + 40, data_size)
        struct.pack_into("<Q", record, position + 24 + 48, data_size)
        record[position + 24 + 64] = len(name)
        record[position + 24 + 65] = 1  # Win32 namespace
        record[position + 24 + 66 : position + 24 + 66 + len(encoded)] = encoded
        position += attribute_length

    if data_runs is not None:
        assert data_runs[-1] == 0
        runlist_length = len(data_runs)
        attribute_length = _align8(64 + runlist_length)
        struct.pack_into("<III", record, position, 0x80, attribute_length, 1)
        struct.pack_into("<H", record, position + 0x0E, 2)
        struct.pack_into("<Q", record, position + 0x10, 0)  # start VCN
        struct.pack_into("<Q", record, position + 0x18,
                         (data_size + NTFS_CLUSTER - 1) // NTFS_CLUSTER - 1)
        struct.pack_into("<H", record, position + 0x20, 64)  # run offset
        struct.pack_into("<Q", record, position + 0x28, data_size)
        struct.pack_into("<Q", record, position + 0x30, data_size)
        struct.pack_into("<Q", record, position + 0x38, data_size)
        record[position + 64 : position + 64 + runlist_length] = data_runs
        position += attribute_length

    struct.pack_into("<I", record, position, 0xFFFFFFFF)
    struct.pack_into("<I", record, 0x18, position + 4)
    struct.pack_into("<I", record, 0x1C, NTFS_RECORD_SIZE)

    # Update sequence array, applied last.
    struct.pack_into("<H", record, 0x30, 0x0001)
    for sector in range(NTFS_RECORD_SIZE // NTFS_SECTOR):
        trailer = (sector + 1) * NTFS_SECTOR - 2
        struct.pack_into("<H", record, 0x30 + 2 * (sector + 1),
                         struct.unpack_from("<H", record, trailer)[0])
        struct.pack_into("<H", record, trailer, 0x0001)
    return record


def build_ntfs() -> bytearray:
    image = bytearray(NTFS_TOTAL_SECTORS * NTFS_SECTOR)
    boot = bytearray(NTFS_SECTOR)
    boot[0:3] = b"\xEB\x52\x90"
    boot[3:11] = b"NTFS    "
    struct.pack_into("<H", boot, 0x0B, NTFS_SECTOR)
    boot[0x0D] = NTFS_SPC
    struct.pack_into("<Q", boot, 0x28, NTFS_TOTAL_SECTORS)
    struct.pack_into("<Q", boot, 0x30, NTFS_MFT_LCN)
    struct.pack_into("<Q", boot, 0x38, 100)
    boot[0x40] = 0xF6  # -10 => 1024-byte records
    boot[0x44] = 0xF6
    struct.pack_into("<Q", boot, 0x48, 0x4E54465331323334)
    boot[0x50] = 3
    boot[0x51] = 1
    boot[510] = 0x55
    boot[511] = 0xAA
    image[0:NTFS_SECTOR] = boot

    mft_offset = NTFS_MFT_LCN * NTFS_CLUSTER
    runlist = bytes([0x21, 0x08, NTFS_MFT_LCN, 0x00])
    records = [
        _ntfs_record(0, "$MFT", 5, True, False, runlist, 8 * NTFS_CLUSTER),
        _ntfs_record(1, "$MFTMirr", 5, True, False, None, 0),
        _ntfs_record(5, ".", 5, True, True, None, 0),
        _ntfs_record(10, "deleted.dat", 5, False, False,
                     bytes([0x11, 0x01, NTFS_DATA_LCN, 0x00]), 1234),
    ]
    for record in records:
        image[mft_offset + record_index(record) * NTFS_RECORD_SIZE :
              mft_offset + record_index(record) * NTFS_RECORD_SIZE + NTFS_RECORD_SIZE] = record

    content = (b"NTFS deleted file content. " * 50)[:1234]
    data_offset = NTFS_DATA_LCN * NTFS_CLUSTER
    image[data_offset:data_offset + len(content)] = content
    return image


def record_index(record: bytearray) -> int:
    return struct.unpack_from("<I", record, 0x2C)[0]


def write_fat(image: bytearray, values: dict[int, int]) -> None:
    for copy in range(FATS):
        base = (FAT_START + copy * FAT_SIZE) * SECTOR
        struct.pack_into("<H", image, base + 0, 0xFFF8)
        struct.pack_into("<H", image, base + 2, 0xFFFF)
        for cluster, value in values.items():
            struct.pack_into("<H", image, base + cluster * 2, value)


def build() -> bytearray:
    image = bytearray(DISK_SECTORS * SECTOR)

    # MBR: one FAT16 partition.
    mbr = bytearray(SECTOR)
    entry = 446
    mbr[entry + 4] = 0x06
    struct.pack_into("<I", mbr, entry + 8, PART_START)
    struct.pack_into("<I", mbr, entry + 12, PART_SECTORS)
    mbr[510] = 0x55
    mbr[511] = 0xAA
    image[0:SECTOR] = mbr

    # FAT16 boot sector.
    boot = bytearray(SECTOR)
    boot[0:3] = b"\xEB\x3C\x90"
    boot[3:11] = b"MSDOS5.0"
    struct.pack_into("<H", boot, 0x0B, SECTOR)
    boot[0x0D] = SPC
    struct.pack_into("<H", boot, 0x0E, RESERVED)
    boot[0x10] = FATS
    struct.pack_into("<H", boot, 0x11, ROOT_ENTRIES)
    struct.pack_into("<H", boot, 0x13, PART_SECTORS)
    boot[0x15] = 0xF8
    struct.pack_into("<H", boot, 0x16, FAT_SIZE)
    boot[0x18] = 63
    boot[0x1A] = 255
    struct.pack_into("<I", boot, 0x1C, PART_START)
    boot[0x26] = 0x29
    struct.pack_into("<I", boot, 0x27, 0x44524B52)
    boot[0x2B:0x36] = b"DISKRECO   "
    boot[0x36:0x3E] = b"FAT16   "
    boot[510] = 0x55
    boot[511] = 0xAA
    image[PART_START * SECTOR : (PART_START + 1) * SECTOR] = boot

    write_fat(image, {CLUSTER_KEEP: 0xFFFF, CLUSTER_SUB: 0xFFFF})

    keep_data = b"DiskReco integration fixture - keep this file.\r\n"
    image[cluster_offset(CLUSTER_KEEP) : cluster_offset(CLUSTER_KEEP) + len(keep_data)] = keep_data

    deleted_data = b"This file was deleted. Its FAT chain is free, so recovery assumes contiguous clusters.\r\n"
    image[
        cluster_offset(CLUSTER_DELETED) : cluster_offset(CLUSTER_DELETED) + len(deleted_data)
    ] = deleted_data

    long_deleted_data = b"Deleted file with a second cluster of data.\r\n" * 2
    image[
        cluster_offset(CLUSTER_DELETED_LONG) : cluster_offset(CLUSTER_DELETED_LONG)
        + len(long_deleted_data)
    ] = long_deleted_data

    inner_data = b"Inner deleted file.\r\n"
    image[cluster_offset(CLUSTER_INNER) : cluster_offset(CLUSTER_INNER) + len(inner_data)] = inner_data

    # Root directory.
    root = bytearray(ROOT_SECTORS * SECTOR)
    label = bytearray(32)
    label[0:11] = b"DISKRECO   "
    label[11] = 0x08
    root[0:32] = label

    keep_entry = bytearray(32)
    put_short(keep_entry, "KEEP    TXT", 0x20, CLUSTER_KEEP, len(keep_data))
    root[32:64] = keep_entry

    root[64:96] = deleted_entry("DELETED TXT", 0x20, CLUSTER_DELETED, len(deleted_data))
    root[96:128] = deleted_entry("REPORT  TXT", 0x20, CLUSTER_DELETED_LONG, len(long_deleted_data))

    sub_entry = bytearray(32)
    put_short(sub_entry, "SUB        ", 0x10, CLUSTER_SUB, 0)
    root[128:160] = sub_entry
    root[160] = 0x00
    image[ROOT_START * SECTOR : (ROOT_START + ROOT_SECTORS) * SECTOR] = root

    # Subdirectory cluster.
    sub = bytearray(SECTOR)
    dot = bytearray(32)
    put_short(dot, ".          ", 0x10, CLUSTER_SUB, 0)
    sub[0:32] = dot
    dotdot = bytearray(32)
    put_short(dotdot, "..         ", 0x10, 0, 0)
    sub[32:64] = dotdot
    sub[64:96] = deleted_entry("INNER   TXT", 0x20, CLUSTER_INNER, len(inner_data))
    sub[96] = 0x00
    image[cluster_offset(CLUSTER_SUB) : cluster_offset(CLUSTER_SUB) + SECTOR] = sub

    # Carving payloads in free clusters 7 and 8.
    pdf = b"%PDF-1.4\n1 0 obj\n<< /Type /Catalog >>\nendobj\ntrailer\n%%EOF\r\n"
    jpeg = b"\xFF\xD8\xFF\xE0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00" + b"\x00" * 32 + b"\xFF\xD9"
    image[cluster_offset(CLUSTER_CARVE) : cluster_offset(CLUSTER_CARVE) + len(pdf)] = pdf
    image[cluster_offset(CLUSTER_CARVE + 1) : cluster_offset(CLUSTER_CARVE + 1) + len(jpeg)] = jpeg

    return image


def main() -> None:
    output = Path(__file__).with_name("fat16-deleted.img")
    image = build()
    output.write_bytes(image)
    digest = hashlib.sha256(image).hexdigest()
    print(f"wrote {output} ({len(image)} bytes)")
    print(f"sha256 {digest}")

    ntfs_output = Path(__file__).with_name("ntfs-deleted.img")
    ntfs_image = build_ntfs()
    ntfs_output.write_bytes(ntfs_image)
    print(f"wrote {ntfs_output} ({len(ntfs_image)} bytes)")
    print(f"sha256 {hashlib.sha256(ntfs_image).hexdigest()}")


if __name__ == "__main__":
    main()
