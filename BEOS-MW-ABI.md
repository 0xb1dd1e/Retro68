# Experimental Metrowerks ABI bridge

The BeOS GCC 16 target supports an opt-in compiler/runtime bridge through
`-fmetrowerks-abi`. Ordinary GCC compilation and linking retain the existing
ABI. The bridge is experimental. The `tools/` workflow prepares a separate R5
header/import SDK and rewrites native import names at the object boundary.
An emulator test has loaded `libbe` and run a small BApplication/BWindow/BView
program through its draw, mouse and key callbacks.

## Compiler and runtime

The compiler places recognized native classes’ vptrs according to their
declaration order. BMessage retains `what` at offset zero and its vptr at
offset four. GCC subclasses install translated tables after constructing
their bases. Constructor handling preserves native BInvoker vptrs and
installs supported secondary-base table groups.

Virtual calls use `__beos_vtable_slot`, which distinguishes ordinary GCC,
native Metrowerks and translated tables. The translated table has a native
header and an Itanium RTTI prefix. RTTI helpers handle native class names
and base lists, translated tables, and casts to void. Failed translated
BMessage casts preserve null before pointer adjustment, allowing failed
reference casts to reach `__cxa_bad_cast`.

On BeOS, this option retains Itanium symbol names in XCOFF. The old behavior
of merely dropping `_Z` generated invalid digit-leading labels. `mw-rewrite.py`
maps undefined C++ references against a signature database built from the
matching R5 import archives. It preserves existing XCOFF string offsets,
including auxiliary symbol records, and leaves GCC allocation operators with
the GCC runtime.

The link specification adds `-lretrobeosmw -lsupc++` inside the existing
library group when the option is enabled. CMake builds `libretrobeosmw.a`
from three files in `libretro`. It leaves the existing startup and newlib
libraries in place. Its RTTI records use constant Itanium layouts, avoiding
dynamic startup initialization and the assembler’s failure on the original
BSS-based definitions.

## Destructor flags

The compiler emits zero for ordinary destruction and two for a virtual
deleting destructor. For nonvirtual delete, the ordinary destructor receives
zero and the caller invokes operator delete separately.

The single destructor slot in a translated native table points to a bridge
that interprets the low halfword as signed. It selects GCC’s complete
destructor for negative values and zero, and GCC’s deleting destructor for
positive values. This applies to primary and supported secondary tables.
The bridge has separate entry points for vptr offsets zero and four.

The native BString instruction test confirms that `-1` and `0` release the
owned character buffer without freeing the object, while `1` and `2` release
the buffer and free the object. Both native and bridge tests also cover
`-32768`, `65535`, `65536` and `65537` to check halfword interpretation.

Translated tables are cached under a lock and published after initialization.
The cache holds 64 table variants of at most 120 slots each. Invalid metadata
and exhaustion abort, preventing execution with a partially translated table.

## Validation

The host CMake test `BeOSMW.Runtime` exercises table translation, cache reuse,
ordinary GCC slot lookup, native RTTI/base offsets, offset-four objects,
primary and secondary destructor dispatch, signed flags and concurrent
construction. It also runs real host C++ dynamic_cast against a translated
single-inheritance table, cross-casts between primary and secondary bases of a
translated GCC class, and synthetic native multiple-inheritance metadata. The
native fixture covers casts from a secondary subobject to the complete object
and sibling bases, and rejects an ambiguous duplicate base at distinct
offsets.

```sh
cmake --build HOST_BUILD --target BeOSMWRuntimeTest
ctest --test-dir HOST_BUILD -R '^BeOSMW.Runtime$' --output-on-failure
```

The separate native instruction test requires an extracted libbe and its
matching symbol map. See `BeBoxTests/README.md`. SDK preparation, signature
generation and C++ compile/link steps are documented in `tools/README.md`.

GCC target tests cover native/derived BMessage layout, ordinary and namespaced
GCC classes, valid Itanium labels, destructor arguments, failed pointer and
reference casts, casts to void, and rejection of native virtual inheritance.
The source tests compiled and assembled at `-O0` and `-O2` with the scratch
compiler. Their dump assertions were checked directly because DejaGnu was
unavailable at first. DejaGnu is now installed; the six BeOS tests in
`g++.target/powerpc` pass in the target GCC build (19 expected passes,
including dump and assembler checks). Re-run them with:

```sh
SHELL=/bin/bash CONFIG_SHELL=/bin/bash make -C BUILD/gcc check-g++ \
  RUNTESTFLAGS="powerpc.exp=beos-mw-*"
```

Default `cxx_basic` and `cxx_exceptions` assembly matched the installed
compiler at both optimization levels. Both programs linked and
converted to PEF with the option enabled. A wrapper-built BMessage/BString
program also ran on the emulator, and a native `BApplication` reached its
window, draw, synthetic mouse and key callbacks. The test records are in
`/tmp/retro68-libbe-tests/` for this run.

The host runtime test passed under AddressSanitizer and UndefinedBehaviorSanitizer.
The BeOS runtime libraries built through the target CMake configuration.
SDK preparation produced import archives and 5,994 native C++ signatures;
the C++ wrapper compiled, rewrote and linked emulator programs. The full Mac
PowerPC compiler rebuild completed in a scratch tree. A simple optimized C++
code-generation probe matched the installed Mac compiler byte for byte.
Installed tools were not replaced.

## Remaining work

The native import-name and header-preparation workflow is implemented and has
passed an emulator fieldapp run. The shared-image lifecycle emulator check
also passed: an add-on constructor ran, its export was called, and its
destructor ran during unload. The shared unwinder passed self-catch and both
cross-image directions in the emulator: the main image caught an add-on throw,
and the add-on caught a main-image throw. During diagnosis, the scratch GCC
build was found to have a stale `md-unwind-support.h` symlink to `no-unwind.h`;
after correcting it, the rebuilt unwinder included the BeOS TOC restoration
hook and the staged cross-image test exited with status 0. A follow-up
unload/reload run also passed: each unload returned `B_OK`, the main image
caught after the first unload, and the reloaded add-on self-caught and crossed
exceptions in both directions.

Virtual inheritance from recognized native bases is rejected. The bridge
therefore does not implement negative-flag virtual-base destruction rules.
Native RTTI walking now examines all listed base paths, computes secondary-base
offsets, and rejects duplicate target subobjects at distinct offsets. The
host fixtures cover that behavior, but do not establish that every R5 native
class exposes metadata in this exact layout. The walker does not interpret
base access metadata. An emulator test against the real `BFile` hierarchy
passed casts from its secondary `BPositionIO` subobject to `BNode`,
`BStatable`, and `BFile`, plus the sibling-base and complete-object casts. It
used the scratch compiler built from this source tree: the installed compiler
was stale and emitted native C++ import names the rewriter could not map.
Physical BeBox qualification remains pending.

## Provenance

Compiler changes were ported from `memsom/retro68-beos`, comparing base
`862dd1e94144de5a5842f7a683870a098045a1eb` with tip
`2898e5d9d1db4e1ddaa537949088829d3402b239`. The existing destructor port
records commits `29a5c98c20` and `7e2474ac19` separately.

Runtime sources were adapted from `memsom/beos-powerpc-compiler`, commit
`a5ba158db15b73e5fc1ffeb417ba431e74f59cac`, files `runtime/beos-vtable.c`,
`runtime/beos-rtti.cc` and the slot resolver in `runtime/beos-crt0.s`.
Local adaptations include signed destructor dispatch, constant RTTI records,
cache locking and limits, C slot lookup, null-preserving casts, namespaced
class exclusions, and BeBox build/link integration.
