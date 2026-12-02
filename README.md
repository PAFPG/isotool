# ISO Tool

![ISO Tool](logo.jpg)

Inspect and modify ISO 9660 disc images on Windows and Linux. ISO Tool reads ISO and BIN
images and provides directory inspection, sector diagnostics, file
replacement, sector copying, MD5 reporting, and padding removal.

![Language: C](https://img.shields.io/badge/C-00599C?style=flat-square&logo=c&logoColor=white) [![License: MIT](https://img.shields.io/badge/License-MIT-2E7D32?style=flat-square)](LICENSE) [![Windows binaries, Linux source](https://img.shields.io/badge/Windows%20binaries%20%7C%20Linux%20source-555555?style=flat-square)](docs/BUILD.md)

## Features

- Display ISO 9660 volume and directory information.
- Detect ISO and BIN image layouts.
- Find files by logical block address and dump individual sectors.
- Read ISOPuzzle `.flg` files for ISO images and report bad sectors and affected files.
- Import and export files, recursively import directories, and copy sectors.
- Calculate MD5 hashes for padded and unpadded images.
- Verify raw BIN sectors: EDC and ECC P/Q for Mode 1 and Mode 2 XA Form 1; EDC when present for Mode 2 XA Form 2.
- Convert Mode 1 and Mode 2 XA Form 1 BIN sectors to ISO without shifting LBAs.
- Remove trailing ISO or BIN padding without changing the retained sectors.
- Colorized help output when the terminal supports ANSI escape sequences.

## Usage

> [!CAUTION]
> Commands such as `import-file` and `import-dir` write to the target image.
> Work on a copy to preserve your original.

```text
isotool.exe <command> <command_params>
```

Run `isotool.exe --help` for the build version, build number, date, compiler
metadata, and the complete command list.

### Commands

- `info <file>` - Displays the primary volume descriptor and, for BIN, counts physical sectors by mode and XA form.
- `dir <file> [--offset|--hex-offset]` - Lists every directory and file in the image with its size and start LBA, or its byte offset in decimal or hex.
- `find-file <file> <lba>` - Prints the path of the file or directory that owns the given sector.
- `dump <file> <lba>` - Prints a hexadecimal dump of one 2048-byte sector.
- `isopuzzle <iso> <isopuzzle_flg_file> [--verify]` - Reads an ISOPuzzle `.flg` file and lists the bad sectors with the files they affect; `--verify` marks sectors that now contain data as fixed (ISO only).
- `verify <iso|bin>` - Checks ISO 9660 structure for both formats and additionally checks raw sector integrity for Mode 1 and Mode 2 XA BIN images.
- `bin2iso <bin> <new-iso>` - Extracts Mode 1 and XA Form 1 payloads without shifting LBAs; drops all padding if it contains XA Form 2.
- `compare <image-a> <image-b>` - Compares ISO and BIN sector payloads by LBA, reporting differing ranges and affected paths on each side.
- `empty <file>` - Scans the image for all-zero sectors and lists the files that contain them.
- `import-file <image> <file> <lba>` - Replaces the contents of the file stored at the given LBA with a file of exactly the same size.
- `import-dir <image> <directory>` - Recursively replaces image files with the same-named, same-sized files from a directory, skipping identical, all-zero, and size-mismatched ones.
- `export-file <image> <lba> <file>` - Extracts the file stored at the given LBA to a file on disk.
- `copy-sectors <src> <dst> <lba> [end]` - Copies one sector, or the inclusive LBA range up to `end`, from the source image to the destination image.
- `hash <file>` - Calculates the MD5 of the image data and, when the file has trailing padding, of the padded image as well.
- `strip <file> <unpadded_file>` - Removes trailing padding while preserving the original ISO or raw BIN sector layout.

Examples:

```powershell
.\build\isotool.exe info disk.iso
.\build\isotool.exe dir disk.iso --offset
.\build\isotool.exe dump disk.iso 16
.\build\isotool.exe isopuzzle disk.iso disk.flg --verify
.\build\isotool.exe verify CDMAG10.BIN
.\build\isotool.exe verify disk.iso
.\build\isotool.exe bin2iso CDMAG10.BIN CDMAG10.iso
.\build\isotool.exe compare CDMAG10.BIN CDMAG10.iso
.\build\isotool.exe hash disk.iso
.\build\isotool.exe strip disk.iso disk-unpadded.iso
```

`copy-sectors` uses the source and destination image as its first two
arguments. With no `end` value, it copies one sector; otherwise it copies the
inclusive LBA range. Copies and imports write logical payloads; a BIN target
gets new EDC and ECC P/Q codes for the updated sectors. `strip` preserves the
input format: stripping a BIN keeps the complete 2352-byte sectors that belong
to the volume, including their headers and parity.

`isopuzzle` is the former `bads <iso> <flg>` command. Use `verify <bin>` to
check every physical sector of a raw 2352-byte BIN without a flag file.
It shows progress, reports integrity issues by LBA with their ISO 9660 paths when available,
and still scans if the directory cannot be read. Mode 1 and Mode 2 XA Form 1
are checked with EDC and ECC P/Q; XA Form 2 has no ECC, and sectors with an
omitted (zero) EDC are counted separately. Each flagged sector displays EDC,
ECCP and ECCQ status. EDC is a checksum of the protected sector bytes. P and
Q are error-correction parity fields; Q also covers the stored P bytes.
When only Q fails, the stored Q parity disagrees with the sector, but that
alone does not prove that the file payload changed. This is not a comparison
against a known-good copy. `n/a` means the format has no such field,
`missing` means the optional EDC is absent, and `skipped` means the check
could not be performed. Sector reports use `LBA <number>: BAD | <details> | File/Dir: <path>`
when a path is known. A Q-only mismatch is reported as `WARN` and still counts
as an integrity issue. An all-zero raw sector is reported as `BAD | Blank sector`
without EDC/ECC statuses; an all-zero payload with valid metadata and parity
is not an integrity issue. The summary
`Sectors with integrity issues` counts flagged sectors, not damaged files.
BIN verification ends with a deduplicated list of files associated with
flagged sectors, when their paths are available. This is not a list of proven
file-content errors. Format detection, help, and scan diagnostics use color on
supported terminals and plain text when redirected. Headings are blue, paths
cyan, successful results green, warnings yellow, and failed checks red.
In the BIN summary, a path is yellow if it only has `WARN` sectors and red
if it has any `BAD` sector.
`hash`, `strip`, `empty`, `bin2iso`, `copy-sectors`, and BIN verification show
an updating progress bar in a terminal and a final `100%` line when redirected
on successful completion. `empty`, `bin2iso`, and BIN verification read in
batches of 128 sectors; BIN verification still checks each sector separately.

BIN verification reports the ISO 9660 structure result separately and runs
the sector scan even if the structure check fails. A structural issue, read
error, or partial final sector returns failure. A completed sector scan with
integrity issues alone still returns success.

For both formats, the structure check verifies the descriptor sequence,
declared volume size, and primary ISO 9660 directory tree and extent bounds
for a single volume with 2048-byte logical blocks. It allows trailing padding
and stops at the first structural issue. It does not validate alternate
directory trees (such as Joliet) or path tables. On ISO images this is the only
check, and the summary explicitly says that file integrity was not verified.
Compare against a trusted image or checksum to verify file contents.

BIN payloads are interpreted per sector: Mode 1 and Mode 2 XA Form 1 have 2048
bytes; XA Form 2 has 2324. `info` reports counts by sector type, including
padding. `dump` and `empty` can inspect the entire Form 2 payload. ISO 9660
file access, logical hashes, and logical sector copies require 2048-byte blocks.
Writing XA Form 1 preserves its subheader and regenerates EDC and ECC P/Q;
a blank XA sector cannot be reconstructed without its subheader. `strip`
retains complete raw sectors, even when a retained sector is Form 2.

`compare` opens both images read-only and supports ISO–ISO, BIN–BIN, and
ISO–BIN in either order. It compares payloads at the same LBA, not files by
name. BIN headers and EDC/ECC are not compared; use `verify` for those.
Mode 1, XA Form 1, and XA Form 2 are supported; different payload sizes count
as differences, and an unsupported full BIN sector is an error. Both inputs
need a readable primary volume descriptor at LBA 16 and a complete declared
volume. If a directory cannot be read, sector comparison continues without
paths for that image.

Consecutive differences are grouped by LBA range, with separate totals for
volume and padding. A sector is counted as a volume difference if it belongs
to the declared volume on either side. An incomplete frame after the volume
is reported as partial padding and compared byte-for-byte only within the
same format, since it is not a full logical sector. Exit codes: `0` for no
differences, `1` for differences, `2` for usage or comparison errors.

`bin2iso` does not verify ECC or shift LBAs. It retains representable padding
unless the padding contains XA Form 2, in which case it writes only the declared
ISO volume. It rejects Form 2 inside the volume instead of truncating payloads.
The output must be a new file; a partial sector in the converted range fails.
`hash` uses logical blocks for the volume and, as before, raw bytes for BIN
padding. Audio, non-XA Mode 2, and CUE track layouts are not supported.
Format selection uses the filename extension, not a CUE parser.

Formats are compiled-in plugins. Each implements [ImageFormat](src/image_format.h)
and is registered in [image_format.c](src/image_format.c). The CLI passes source
and destination formats separately, so a sector copy can cross formats without
changing global state.

## Screenshots

![ISO Tool command-line help](docs/screenshots/isotool.webp)

*&#128247; Command-line help*

## Notes

Prebuilt packages are for Windows. On Linux, use `./build/isotool` in place
of `isotool.exe` in the examples above. On Linux, `import-dir` skips symbolic
links and special files. `strip` refuses to overwrite its own input, including
through a hard link or symbolic link.

## References

- [Build and test guide](docs/BUILD.md) for Windows and Linux.

### Source layout

- [isotool.c](src/isotool.c) selects the command and manages its directory index. The [command table](src/cli.c) drives both dispatch and `--help`.
- Each [command](src/commands/) has its own implementation. To add one, declare its handler in [commands.h](src/commands/commands.h) and register its arguments and directory requirements in the command table.
- [directory.c](src/directory.c) loads and searches ISO 9660 directory entries; [volume.c](src/volume.c) reports volume metadata.
- [file_ops.c](src/file_ops.c) implements import, export and sector copying through the checked [image I/O helpers](src/image_io.c). The [IsoPuzzle command](src/commands/isopuzzle.c) owns the `.flg` reader; it shares scan helpers with `empty`.

## Credits & AI Disclosure

[![Polish Amiga Floppy Preservation Group](docs/userbar-blue.png)](https://www.pafpg.pl)

Created by **ZeeWolf** <zeewolf16@gmail.com> of [Polish Amiga Floppy
Preservation Group](https://www.pafpg.pl). Parts of the implementation were
created with AI support.

## License

This project's own code is licensed under the MIT License. See [LICENSE](LICENSE)
for the full text. The MD5 implementation has a separate attribution notice
in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
