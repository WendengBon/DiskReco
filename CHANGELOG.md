# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/).

## [0.1.0] — 2026-12-12

First development snapshot. This is **not** a production release; real-media
validation and the XP SP3 smoke test are still required.

### Added

- Windows XP SP3 x86 build configuration (`xp-x86`: Ninja + v141 14.16 + Windows
  SDK 7.1A + static UCRT, `/MT`, `/SUBSYSTEM:CONSOLE,5.01`, `_WIN32_WINNT=0x0501`),
  plus an equivalent MSBuild `v141_xp` fallback (`xp-x86-vs`).
- Read-only disk layer for image files and `\\.\PhysicalDriveN` with sector-aligned
  bounce reads.
- MBR primary partition parsing and EBR extended-partition chain walking.
- NTFS 3.1: boot sector, MFT `$DATA` runlist, update-sequence fixups, `$FILE_NAME`,
  resident/non-resident `$DATA`, deleted-record scan with parent-path reconstruction,
  recovery.
- FAT12/16/32: BPB, FAT entry cache, cluster chains, root/subdirectory traversal,
  VFAT long names, deleted-entry scan, recovery with contiguous fallback;
  optional FAT32 high-word candidate enumeration with signature validation.
- Static carving registry for JPEG, PNG, PDF, and ZIP (no dynamic plugin ABI).
- Safe output writer (path sanitisation, `CREATE_NEW`, collision suffixes,
  same-physical-disk refusal for raw sources).
- UTF-8 JSON reports.
- CLI commands: `info`, `scan`, `recover`, `carve`.
- Unit tests (37) and deterministic FAT16/NTFS synthetic-image integration tests.
- Constraint layer: `AGENTS.md`, `docs/PROJECT_SIGNALS.md`,
  `docs/LEGAL_COMPLIANCE.md`, `SECURITY.md`, `docs/BUILD.md`,
  `docs/xp-smoke-test.md`.

### Known limitations

- No GPT, ReFS, exFAT, APFS, or ext4.
- NTFS compressed streams and EFS-encrypted streams are skipped, never bypassed.
- NTFS `$ATTRIBUTE_LIST` continuation extents are not followed.
- FAT32 deleted-entry high 16 cluster bits: low bits are used by default;
  `--fat32-deep` performs a bounded high-word candidate search with extension
  signature validation and marks the result low-confidence.
- Carving does not reconstruct fragmented files.
- Windows XP SP3 is a compatibility target, not a security-supported platform.

### Licensing

- Released under AGPL-3.0-only. No third-party runtime dependencies.
- TestDisk/PhotoRec (GPL-2.0) code is not used; parsers are independently written
  from public format documentation.
