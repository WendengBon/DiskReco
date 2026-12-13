# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/).

## [0.1.0] — 2026-12-13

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
- Unit tests (38) and 8 deterministic FAT16/NTFS synthetic-image integration
  tests, run against both the development configuration and the XP release
  binary.
- Constraint layer: `AGENTS.md`, `docs/PROJECT_SIGNALS.md`,
  `docs/LEGAL_COMPLIANCE.md`, `SECURITY.md`, `docs/BUILD.md`,
  `docs/xp-smoke-test.md`.

### Changed

- Image-level CLI tests are no longer restricted to development builds. With
  elevation no longer mandatory, the XP release binary runs the same 8
  integration tests as `dev-x86`, covering the actual distributable executable.
- NTFS scans now distinguish zeroed, unallocated MFT slots from genuinely
  corrupt records. Preallocated empty slots are counted separately (`empty
  slots`) and no longer reported as corruption or counted toward the
  consecutive-read-failure guard, which could otherwise abort scans of volumes
  with large preallocated MFTs. Added `ntfs::is_zeroed_slot`, a unit test, and
  an integration assertion on the synthetic NTFS image (28 empty slots,
  0 corrupt records). Recovery results are unchanged.

### Fixed

- Release archive now bundles the complete corresponding source alongside
  `diskreco.exe`: `src/`, `CMakeLists.txt`, `CMakePresets.json`, `cmake/`,
  `scripts/`, `tests/`, AGENTS.md and editor config. Previously the ZIP carried
  only the binary and documentation, which did not satisfy AGPL-3.0 §6 or the
  project's own `LEGAL_COMPLIANCE.md` §3.1 checklist. Build trees, development
  artifacts and the `package/` directory remain excluded.
- Release binaries no longer force a UAC elevation prompt on every launch.
  The `/MANIFESTUAC:requireAdministrator` link option contradicted the tool's
  own design (only raw-device access needs elevation; image files do not) and
  made double-clicked launches on Windows 10/11 flash and disappear behind
  UAC/SmartScreen. All builds are now `asInvoker`; elevation is requested only
  when the user explicitly right-clicks "Run as administrator", and `disk_open`
  already reports a clear error when a physical drive is opened unelevated.
- A no-argument interactive launch now prints the help text and waits for
  Enter instead of exiting immediately, so double-clicked console windows stay
  readable. Scripted and CI invocations pass arguments and are unaffected.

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
