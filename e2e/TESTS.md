# End-to-end tests

## Running the suite

The public release smoke test is a PowerShell script that generates its own
ISO. See [the release guide](../docs/BUILD.md#release-bundle) for `smoke` and
`full` modes. The pytest suite described below is available only in the
private checkout.

With Python and `pytest` installed, run `python -m pytest -q e2e` from the
repository root. To exercise only an existing CLI binary, run
`python -m pytest -q e2e/test_isotool.py`. The suite looks in `build/`, then
the project root, for `isotool` on Linux or `isotool.exe` on Windows. Set
`ISO_TOOL_EXE` to select another executable explicitly; a missing explicit path fails instead of falling back.

No disc images or flag files are needed in the checkout. `fixture_images.py`
generates a deterministic ISO 9660 directory tree, a padded Mode 1 BIN, and an
IsoPuzzle `.flg` file under the ignored `e2e/fixtures/` directory. Tests that
modify images work on their own copies. The generator also writes
`synthetic_invalid_extent.iso`, where a file record points into padding beyond
the declared volume. Run `isotool verify e2e/fixtures/synthetic_invalid_extent.iso`
to see the structural failure.

## CLI tests

- `info`, `dir`, `find-file`, `dump`, and `empty` check format detection,
  directory traversal, location modes, sector ownership, and scan output.
- `hash` compares logical payload and padding hashes with `hashlib`, including
  batch boundaries on ISO and raw BIN input.
- `isopuzzle --verify` reads the generated flag file with an ISO and rejects BIN
  input. `verify` independently checks raw BIN sector integrity: a zero-filled payload is
  valid, but a blank frame or a change to data, EDC, P, or Q must be reported.
  The tests also cover XA Form 1 and Form 2, ISO 9660 paths, scanning despite an
  unreadable directory, and the final progress line when output is redirected.
  The BIN scan reports filesystem structure and sector integrity separately,
  including a case where both checks report issues.
  ISO verification accepts padding and ignores file contents; it rejects a
  truncated volume, an invalid descriptor or directory record, and extents
  outside the declared volume.
- `import-file`, `export-file`, and `import-dir` round-trip ISO content. BIN
  imports and ISO-to-BIN sector copies are compared byte-for-byte with a Python
  reference encoder for BCD sector addresses, EDC, and Reed-Solomon P/Q parity.
  The tests check final-sector slack, neighboring frames, and image padding.
- `copy-sectors` also copies BIN payloads to ISO. `bin2iso` preserves Mode 1
  padding across batch boundaries, rejects partial frames, and refuses to
  overwrite existing output. XA tests cover Form 1 file round-tripping and ECC,
  Form 2 mode reporting and full payload dumps, and the difference between
  omitting Form 2 padding and rejecting Form 2 inside the volume. Progress
  tests check redirected output for the final bar without intermediate updates
  or ANSI color codes.
- `compare` checks cross-format payload equality, ignores BIN parity changes,
  compares XA payload sizes, groups differences across batches, and reports
  padding separately from the volume. It rejects incomplete volumes.
- `strip` removes ISO and BIN padding without changing retained sectors.
  POSIX-only tests cover same-file, hard-link, and symlink output aliases and
  ensure `import-dir` does not follow directory symlinks.

## MD5 library tests

`test_md5.py` uses `ctypes` to compare streaming and cloned contexts against
`hashlib` at 18 lengths and 7 chunk sizes, including unaligned input. To use an
existing library, set `MD5_TEST_DLL` to its path. Otherwise the suite builds a
test library using `CC` (default: `cc`) on Linux or MinGW Clang on Windows.
Set `MD5_TEST_ARCHES` to a comma-separated list of supported `-march` targets
when testing multiple compiler targets.
