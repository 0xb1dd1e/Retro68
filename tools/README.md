# Experimental BeOS C++ tools

These tools prepare and validate an experimental PowerPC BeOS R5 SDK and
compile programs against its native imports. The compatibility utilities
`mw-demangle.py`, `gen-mw-symbols.py` and `mw-rewrite.py` are adapted from
`memson/beos-powerpc-compiler` work at
`a5ba158db15b73e5fc1ffeb417ba431e74f59cac`. The direct-import SDK preparation,
compiler wrapper and validation workflow are Retro68 additions. Retro68-
specific changes and limitations are documented below.

## Prepare an SDK

The extracted SDK must contain `headers/be/BeBuild.h` and a matching `lib/`
directory with `libbe.so` and `libroot.so`. Keep this prepared SDK outside the
source and toolchain trees:

```sh
: "${BEOS_HEADERS:?set this to the extracted BeOS headers directory}"
: "${BEOS_SDK_ROOT:?set this to the prepared SDK output directory}"
: "${RETRO68_TOOLCHAIN:?set this to the Retro68 toolchain directory}"
python3 tools/beos-prepare-sdk.py \
    "$BEOS_HEADERS" "$BEOS_SDK_ROOT" --toolchain "$RETRO68_TOOLCHAIN"
```

This copies the Be kit headers, writes source and library hash manifests,
recursively scans every `.so` in the library directory, creates an import
archive for each one, records exact PEF exports in `native-exports.json`, and
generates `mw-symbols.txt` across all scanned libraries. The default library
directory is the `lib/` directory beside the supplied headers; pass repeated
`--libraries DIR` options to scan additional folders. The SDK also records the
provider-to-archive map in `native-import-archives.json`. Newlib continues to
provide POSIX headers and libraries. The SDK helper applies
small compatibility edits to the copied BeOS headers; it never modifies
extracted source headers.

`MakeImport` can inspect a PEF without target binutils using
`--exports-only --exports-jsonl FILE`; the SDK helper combines those exact
records with their provider library and SHA-256 digest.

## Compile and link

```sh
: "${BEOS_SDK_ROOT:?set this to the prepared SDK directory}"
: "${RETRO68_TOOLCHAIN:?set this to the Retro68 toolchain directory}"
: "${BEOS_RUNTIME_DIR:?set this to the BeOS runtime library directory}"
: "${MAKEPEF:?set this to the MakePEF executable}"
python3 tools/beos-cxx.py --sdk "$BEOS_SDK_ROOT" \
    --toolchain "$RETRO68_TOOLCHAIN" --runtime-dir "$BEOS_RUNTIME_DIR" \
    --rewrite-imports \
    --make-pef "$MAKEPEF" -- \
    -O2 -fno-exceptions -fno-rtti main.cpp -o main.pef
```

`beos-cxx.py` adds `-fmetrowerks-abi`, compiles source files, links against
`libbe.a`, and converts the linked XCOFF image to a plain PEF. Compiler-emitted
native import names are now the default. Pass `--rewrite-imports` for the
compatibility object rewrite when code uses native APIs that have not yet been
annotated in the prepared headers. The wrapper accepts ordinary compiler and
linker arguments after `--`. Object-only builds require one C++ source with
`-c`. Use `-shared` to request a shared image with the experimental init/term
runtime hooks.

The base SDK preparation annotates a reviewed set of fifteen `libbe.so` imports:
`BMessage` construction/destruction, `AddInt32`, `FindInt32`, `AddPoint`, and both `AddString` overloads;
`BString` construction/destruction; `BFile` construction/destruction, `IsReadable`, and `Position`; and
`BNode::InitCheck`; plus the `be_app` data export.
Each binding is checked against one exact export of the expected PEF symbol
class in its provider library and recorded with source-header and library hashes in
`native-import-bindings.json`. Supplying `--toolchain` runs an install-time
GCC-plugin prepass that scans all SDK kits and adds exact, unambiguous bindings.
On the R5 SDK used for verification, the fifteen base bindings plus 6,690
prepass bindings produce 6,705 records. C++ declarations whose names change
use the GCC attribute; 503 exact C function names are recorded and
provider-checked without a redundant attribute. The generated SDK overlays the matching R5 POSIX
`be_setup.h`, `dirent.h`, `size_t.h`, `termios.h`, and `sys/uio.h`
headers where newlib lacks them. A generated `sys/select.h` overlay sets
the R5 default of 256 descriptors before including newlib; the copied socket
header then reuses newlib's bitmap and FD macros. Both include orders are
covered by the hardware tests. The report records failed header scans,
ineligible declarations, unresolved declarations, and exports without a
matched declaration. This prepass uses GCC's plugin API and does not require
Clang. The mapping is tied to the
hash-matched R5 libraries: `libbe.so` SHA-256
`433c375cc6648a4ad483c60074f9a81c6fbc99d52b123ab6deb9214fb35d0adc` and
`libroot.so` SHA-256
`52a4519c99b71b99f9bf5aa7e76d7b8692f872ea48747b1eb3d4649cbbdc10b8`.
The full library scan retains exports from every provider, including duplicate
providers and ambiguous signatures. Declaration annotations are emitted only
where the source declaration and exact export can be resolved. `mw-symbols.txt`
contains signature/provider candidates from every scanned library, so the
compatibility path can use the whole SDK inventory. Ambiguous entries remain
in that inventory and are diagnosed by the rewriter; `--strict` makes them
fatal.

For example, with the matching R5 SDK prepared:

```sh
: "${BEOS_SDK_ROOT:?set this to the prepared SDK directory}"
: "${RETRO68_TOOLCHAIN:?set this to the Retro68 toolchain directory}"
python3 tools/beos-cxx.py --sdk "$BEOS_SDK_ROOT" \
    --toolchain "$RETRO68_TOOLCHAIN" -- \
    BeBoxTests/src/mw_native_imports.cpp -o beos-mw-import-native.pef
```

Add `--compare-rewrite` to run the compatibility
rewriter on a temporary copy and report the names it would change. This leaves
the direct object unchanged and is useful for finding native declarations
that still need reviewed SDK bindings.
Direct mode first compiles a marked probe and checks the emitted name. A GCC
binary that ignores `beos_mw_import` fails immediately; pass `--compiler` and,
when needed, `--compiler-prefix` to select the patched compiler build.
After conversion, the wrapper checks imported PEF symbol kinds and providers
against the SDK bindings. Here `class` is the numeric PEF symbol class:
`class=1` is data and `class=2` is a TVector function descriptor. The binding
manifest also records the readable `class_name`.

The direct-import sample has been linked and run in the emulator and on a
physical BeBox, including the `BFile::Position` import; results are recorded in
`BEOS-MW-ABI.md`.

The example experimental emulator sources are
`BeBoxTests/src/mw_gui_callbacks.cpp`, `mw_shared_addon.cpp` and
`mw_shared_loader.cpp`. Compile the GUI callback fixture with the command
above, using `BeBoxTests/src/mw_gui_callbacks.cpp` as the source. Compile the
add-on with `-shared` and the loader as a plain PEF. The add-on uses
`beos_lib_init`/`beos_lib_term` to run its global constructor and destructor.
These sources are not registered with the default-ABI BeBox CTest suite.

## Shared exception unwinder

`build-beos-unwinder.sh` packages the target GCC 16 libgcc unwind objects as
`libunwind.so`, creates its XCOFF import archive, and writes a separate
`libgcc.a` with the static unwind objects removed. Its arguments are the
installed target toolchain, matching GCC build tree, `libretrobeosinit` build
directory, MakePEF, MakeImport and a new output directory. Link an experimental
image with `-L<output-directory> -lunwind`, and place `libunwind.so` in
`/boot/home/config/lib` when running on R5. `mw_exceptions_addon.cpp` and
`mw_exceptions_cross.cpp` exercise self-catch, both cross-image directions,
and add-on unload/reload with another round of throws and catches.
Link both test images with the unwind import and static C++ runtime in a group,
for example `-L<output-directory> -Wl,--start-group -lunwind -lstdc++
-Wl,--end-group`; the main image's unwind references come from `libstdc++`.
The BeBox emulator test results are recorded in `BEOS-MW-ABI.md`. When using
a scratch GCC build, pass its `gcc/xg++` with `--compiler` and its `gcc/`
directory with `--compiler-prefix`; an installed compiler from an older
Retro68 revision can emit names the import rewriter cannot translate. If that
compiler's link specs do not include the bridge libraries, add
`-lretrobeosmw -lsupc++` to the link group explicitly.

`mw-rewrite.py` accepts one XCOFF object, an output path, and an explicit
signature database:

```sh
python3 tools/mw-rewrite.py input.o output.o \
    --database "$BEOS_SDK_ROOT/mw-symbols.txt" --report
```

Newly generated databases preserve every symbol candidate and its archive
provider. If multiple distinct MW names match a normalized signature, the
rewriter reports the ambiguity and leaves that reference unchanged; pass
`--strict` to fail the rewrite instead. Older two-column databases remain
readable, but cannot report a provider. `--report` also lists cases where one
MW spelling is exported by multiple provider archives.

The rewriter preserves the original XCOFF string table and appends replacement
names. This keeps string offsets in auxiliary records valid. GCC's global
`new`/`delete` operators stay with the GCC runtime so allocations and frees use
the same heap.

## Current limits

The C++ ABI bridge, loader and shared-image path are experimental. The bridge
supports the tested single-inheritance and non-virtual multiple-inheritance
cases. Secondary-base RTTI casts through the real `BFile`/`BPositionIO`
hierarchy pass in the emulator, but the walker does not interpret base access
metadata and the layout has not been validated across all R5 native classes.
Native virtual-base inheritance is rejected, so its destructor rules are not
implemented. Run `BeOSMW.Runtime` on the host and the native BeOS programs in
`BeBoxTests/` before relying on generated applications.


Validate a generated SDK with `tools/test-beos-sdk.py`, using the same
`--sdk`, `--toolchain`, `--compiler`, `--compiler-prefix`, `--runtime-dir`, and
`--make-pef` options as `beos-cxx.py`, plus `--output DIR`. Add
`--hardware-tools "$BEBOX_TOOLS"` (with `BEBOX_TOOLS` set to the host tools
directory) to upload and run on the physical BeBox
through its existing session. This builds five probes, requires zero rewrite
changes, checks runtime output as well as exit status, and saves build logs,
hardware logs and `results.json` under the output directory. It runs no emulator.

Preparation reparses the copied SDK after annotation and fails if a previously
valid header becomes invalid. The report records per-provider unmatched export
counts, name forms, and exact declaration candidates with different signatures.
The wrapper checks prepared header hashes, provider hashes and exact export
class/architecture before compiling, and provider/class again after PEF conversion.
All supplied PEF exports remain available in the manifest and import archives,
including exports without SDK declarations or parseable MW C++ signatures.

The tested R5 tree has two aggregate-header limits: `OpenGLKit.h` references
11 files absent from both the local extracted tree and the BeBox SDK; `Be.h`
combines Be kernel `dprintf` and newlib POSIX `dprintf` declarations with
incompatible C signatures. Component scans continue and both failures are
explicit in `native-import-scan-report.json`. The prepass has not established
ABI equivalence for mismatched signatures or `sound_error`'s exception base;
its Media Kit scan context supplies a global exception declaration only to
inspect declarations. Use the individual prepared kit headers for the validated
application APIs. `--rewrite-imports` remains an explicit transition option;
it cannot supply an export absent from the library or repair an ABI mismatch.
