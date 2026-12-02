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
