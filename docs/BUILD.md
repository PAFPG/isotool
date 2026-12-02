# Building ISO Tool

Run commands from the repository root. On Linux (including WSL), `make` produces a native `build/isotool` and reads the version from `version.psd1` without reserving a new build number. On Windows, the default is TCC/dev:

```powershell
.\build.ps1
.\build.ps1 -BuildType release -Compiler TCC
.\build.ps1 -BuildType release -Compiler clang -Optimization sse2
.\build.ps1 -BuildType memwatch -Compiler TCC
.\build.ps1 -BuildType asan -Compiler clang
.\build.ps1 -BuildType unit -Compiler clang
.\release.ps1
```

## Compiler setup

| Variable | Compiler |
| --- | --- |
| `CLANG_MSVC` | clang targeting `windows-msvc` |
| `CLANG_MINGW_UCRT` | LLVM-MinGW UCRT, targeting `windows-gnu` |
| `CLANG_MINGW_MSVCRT` | LLVM-MinGW msvcrt, targeting `windows-gnu` |
| `TCC_X86`, `TCC_X64` | TCC matching `win32` / `win64` |

Use `Configure: Compiler paths` in VS Code, or:

```powershell
.\configure-compiler-path.ps1 -CompilerTarget mingw-ucrt -CompilerPath C:\path\to\llvm-mingw\bin\clang.exe
.\configure-compiler-path.ps1 -CompilerTarget tcc-x64 -CompilerPath C:\path\to\tcc.exe
```

Builds read process environment first, then saved user environment. Configuration
is usable immediately if no process override exists. An older process value
takes precedence until removed or the terminal is restarted. Invalid configured
paths fail, never silently selecting another compiler. MinGW requires its explicit
variable; only MSVC clang and TCC may fall back to `PATH`. Clang target and MinGW
CRT are verified against `Toolchain`.

## Build parameters

The common parameters are ordered as follows:

| Parameter | Values (default first) |
| --- | --- |
| `BuildType` | `dev`, `release`, `memwatch`, `unit`, `asan` |
| `Compiler` | `TCC`, `clang` |
| `Arch` | `win64`, `win32` |
| `Optimization` | `native`, `sse2`, `sse42`, `avx2` |
| `Toolchain` | `mingw-ucrt`, `msvc`, `mingw-msvcrt` |
| `MsvcRuntime` | `static`, `dynamic` |
| `Upx` | `no`, `yes` |
| `OutputPath` | Optional repository-relative or absolute output path |

TCC supports dev, release, MEMWATCH, and unit. Its `native` profile means the
normal baseline; other CPU profiles are rejected. `Toolchain` is ignored for TCC.
Clang honors CPU and architecture choices in all profiles, uses lld, and checks
the selected installation. Win64 `sse2`, `sse42`, and `avx2` use x86-64,
x86-64-v2, and x86-64-v3 respectively. `MsvcRuntime dynamic` is valid only for
clang/MSVC; the script explicitly passes `-fms-runtime-lib=static` or `dll`.
MinGW uses its selected CRT.

Outputs default to `build\isotool.exe`, `build\isotool-release.exe`,
`build\isotool-memwatch.exe`, `build\isotool-asan.exe`, and
`build\md5-unit.dll`. Successful Windows application builds advance the counter in `version.psd1`
and generate `src\version.h` from `src\version.h.in`; failed builds restore both.

Only release builds embed `resources\icon.ico`, for both TCC and Clang, before
UPX compression. The post-link step uses native Windows resource APIs; no external
resource editor is required. A missing icon or failed resource update fails the build.

MEMWATCH compiles its runtime separately, then instruments the application.
ASan requires clang and an installed architecture-matching runtime. Its DLL is
copied next to the executable. MinGW also requires and stages architecture-matching
`libc++.dll` and `libunwind.dll`, using target-prefix directories for Win32.
ASan rejects UPX. `-Upx yes` requires
`build\upx.exe`, creates a `-upx.exe` companion, and verifies it without replacing
the original.

Unit builds compile the actual MD5 library with the requested compiler/flags
and run `e2e\test_md5.py` against that DLL. This is the existing 126-case
streaming, boundary, unaligned-input, and cloned-context suite, not the CLI E2E
suite. Python/pytest must be installed and Python architecture must match
`-Arch`. Unit `OutputPath` must end in `.dll`; UPX is unsupported for this DLL.

## Release bundle

`release.ps1` accepts `-Upx no|yes` (default `no`), `-OutputPath` (default
`dist`), `-E2E none|smoke|full` (default `smoke`), and the optional
`-RunReleaseTests` switch (off by default). It builds exactly four
clang/MinGW release variants, using UCRT for
Win64 and MSVCRT for Win32. Configure both `CLANG_MINGW_UCRT` and
`CLANG_MINGW_MSVCRT`:

- `isotool.exe`: Win64/SSE2 baseline.
- `isotool-win32.exe`: Win32/SSE2/MSVCRT.
- `isotool-sse42.exe`: Win64/SSE4.2.
- `isotool-avx2.exe`: Win64/AVX2.

Each receives a `--help` smoke test. The bundle includes `LICENSE`,
`THIRD-PARTY-NOTICES.md`, and `SHA256SUMS.txt`. Only exact known legacy/generated
filenames are removed; unrelated files in an existing output directory remain.

Before packaging, the release runs the selected host E2E suite against the
freshly built, uncompressed `isotool.exe` from the initiating checkout:

- `none`: skip host E2E; keep the per-variant `--help` checks.
- `smoke`: run the public synthetic ISO verify/list/export test (no Python or
  private files required). A private checkout uses the same public runner,
  preferring the sibling GitHub checkout when present.
- `full`: run the broader private CLI pytest suite (not the MD5 unit suite).
  Use the private checkout or a public checkout with `..\..\private\isotool`
  available. Install `pytest` in the private checkout's `.venv` or on the
  default Python. An unavailable or failing suite aborts the release.

The public smoke script also accepts `-ExePath <path> -WorkRoot <existing-dir>`
for testing a standalone executable without a package or Windows Sandbox.

On a host with Windows Sandbox enabled, run `.\release.ps1 -RunReleaseTests`
with the existing compiler setup. After packaging and before writing
`SHA256SUMS.txt`, the release tests the freshly created baseline Win64/SSE2
ZIP (`isotool-<build_number>.zip`) in Sandbox, even with `-Upx yes`. The other
variants keep their existing host checks. The Sandbox test generates an ISO
inside its writable work directory, verifies its structure, checks the file
listing, and compares exported bytes with the original payload. It needs no
private fixtures. A Sandbox smoke failure fails the release.

To smoke-test an existing baseline ZIP without rebuilding (replace `57` with
the desired build number):

```powershell
.\scripts\invoke-sandbox-smoke.ps1 `
    -PackagePath (Resolve-Path .\dist\isotool-57.zip).Path `
    -TestScript (Resolve-Path .\scripts\test-release-smoke.ps1).Path
```

## Validation and tasks

The private checkout's pytest suite includes CLI E2E checks against ISO/BIN
images and 126 MD5 unit cases. Unit builds run only the MD5 suite; `Test: E2E`
runs the private CLI suite. See [e2e/TESTS.md](../e2e/TESTS.md) for fixtures
and coverage.

```powershell
.\build.ps1 -BuildType unit -Compiler TCC
.\build.ps1 -BuildType unit -Compiler clang
python -m pytest -q e2e\test_isotool.py --basetemp build\pytest-e2e
```

Default VS Code build is `Build: tcc (dev)`. Other tasks cover clang/TCC
dev/release/MEMWATCH/unit, clang/ASan, `Release`, `Configure: Compiler paths`,
`Format: clang-format`, and `Test: E2E`.
The interactive `Build` task prompts for all eight common parameters, with an
empty output path selecting the profile default. Paths are passed as environment
data instead of PowerShell source text. The `Release` task explicitly passes
`-Upx yes` and creates four originals plus four compressed executables; direct
script calls keep the `Upx=no` default. The task prompts for host E2E (`smoke`
by default) and Windows Sandbox (`no` by default) separately.

On Linux, build with `make` and run `./build/isotool info disk.iso`. In a
checkout with the test sources and fixtures, run `python3 -m pytest -q e2e`
after building.

To repackage staged Windows variants without advancing the build number, run
`.\scripts\package-release.ps1 -SourcePath dist -BuildNumber <number> [-IncludeUpx]`.
The [package manifest](../release-packages.psd1) controls the ZIP contents.
Use `scripts\test-version.ps1` and `scripts\test-windows-resources.ps1` in
PowerShell to check version metadata and post-link resource updates.
