# Experimental BeOS C++ tools

These tools build an experimental PowerPC BeOS R5 SDK and translate C++
references from GCC's ABI names to the Metrowerks names exported by R5
libraries. They are adapted from memsom's `beos-powerpc-compiler` work at
`a5ba158db15b73e5fc1ffeb417ba431e74f59cac`; Retro68-specific fixes and
limitations are documented below.

## Prepare an SDK

The extracted SDK must contain `headers/be/BeBuild.h` and a matching `lib/`
directory with `libbe.so` and `libroot.so`. Keep this prepared SDK outside the
source and toolchain trees:

```sh
python3 tools/beos-prepare-sdk.py \
    /path/to/extracted/headers /path/to/retro68-beos-sdk \
    --toolchain /path/to/retro68/toolchain
```

This copies the Be kit headers, writes a source hash manifest, creates BeOS
import archives and produces `mw-symbols.txt`. Newlib continues to provide
POSIX headers and libraries. The SDK helper applies small compatibility edits
to the copied BeOS headers; it never modifies extracted source headers.

## Compile and link

```sh
python3 tools/beos-cxx.py --sdk /path/to/retro68-beos-sdk \
    --toolchain /path/to/retro68/toolchain --runtime-dir /path/to/runtime \
    --make-pef /path/to/MakePEF -- \
    -O2 -fno-exceptions -fno-rtti main.cpp -o main.pef
```

`beos-cxx.py` adds `-fmetrowerks-abi`, compiles source files, rewrites native
import names in XCOFF objects, links against `libbe.a`, and converts the linked
XCOFF image to a plain PEF. The wrapper accepts ordinary compiler and linker
arguments after `--`. Object-only builds require one C++ source with `-c`.
Use `-shared` to request a shared image with the experimental init/term
runtime hooks.

The example experimental emulator sources are
`BeBoxTests/src/mw_fieldapp.cpp`, `mw_shared_addon.cpp` and
`mw_shared_loader.cpp`. Compile the field app with the command above and
replace `main.cpp` with `BeBoxTests/src/mw_fieldapp.cpp`. Compile the add-on
with `-shared` and compile the loader as a plain PEF. The add-on uses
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
    --database /path/to/retro68-beos-sdk/mw-symbols.txt --report
```

The rewriter preserves the original XCOFF string table and appends replacement
names. This keeps string offsets in auxiliary records valid. GCC's global
`new`/`delete` operators stay with the GCC runtime so allocations and frees use
the same heap.

## Current limits

The C++ ABI bridge, loader and shared-image path are experimental. The bridge
supports the tested single-inheritance and non-virtual multiple-inheritance
cases. Native virtual-base destruction and complete secondary-base RTTI
metadata are not implemented. Run `BeOSMW.Runtime` on the host and the native
BeOS programs in `BeBoxTests/` before relying on generated applications.
