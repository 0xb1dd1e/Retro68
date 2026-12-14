# Experimental Metrowerks ABI bridge

The BeOS GCC 16 target supports an opt-in compiler/runtime bridge through
`-fmetrowerks-abi`. Ordinary GCC compilation and linking retain the existing
ABI. The bridge is experimental. The `tools/` workflow prepares a separate R5
header/import SDK. Its default path uses compiler-emitted names for marked
native imports; `--rewrite-imports` keeps the object-rewrite compatibility
path available for APIs without reviewed bindings.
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

On BeOS, unmarked declarations retain Itanium symbol names in XCOFF. The old
behavior of merely dropping `_Z` generated invalid digit-leading labels.
Marked native imports use the exact MW spelling recorded by the prepared
header. `mw-rewrite.py` remains an opt-in compatibility path for declarations
without those reviewed bindings. It maps undefined C++ references against a
signature database built from the matching R5 import archives, preserves
existing XCOFF string offsets including auxiliary symbol records, and leaves
GCC allocation operators with the GCC runtime.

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
`g++.target/powerpc` pass in the target GCC build (20 expected passes,
including dump and assembler checks). Re-run them with:

```sh
SHELL=/bin/bash CONFIG_SHELL=/bin/bash make -C BUILD/gcc check-g++ \
  RUNTESTFLAGS="powerpc.exp=beos-mw-*"
```

Default `cxx_basic` and `cxx_exceptions` assembly matched the installed
compiler at both optimization levels. Both programs linked and
converted to PEF with the option enabled. A wrapper-built BMessage/BString
program also ran on the emulator, and a native `BApplication` reached its
window, draw, synthetic mouse and key callbacks. The test records were kept in
a temporary host-side directory for that run.

The host runtime test passed under AddressSanitizer and UndefinedBehaviorSanitizer.
The BeOS runtime libraries built through the target CMake configuration.
SDK preparation produced import archives and 5,994 native C++ signatures;
the C++ wrapper compiled, rewrote and linked emulator programs. The full Mac
PowerPC compiler rebuild completed in a scratch tree. A simple optimized C++
code-generation probe matched the installed Mac compiler byte for byte.
Installed tools were not replaced.

## Remaining work

The native import-name and header-preparation workflow is implemented and has
passed the GUI callback fixture on the emulator. The shared-image lifecycle emulator check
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
Seven focused direct-import PEFs ran on the physical BeBox: the BFile secondary-base
RTTI probe, BMessage/BFile calls, the Position update, the AddPoint update, the
data-import probe, the FindInt32 read-after-write probe, and the BString
overload update. The latest calls `BString(const char*)`,
`AddString(const BString&)`, and `~BString()`. It passes on hardware and in
the emulator. It prints
`native-imports status=0 find=0 found=7 point=0 string=0 readable=1 position=0 app=0`; its
compatibility comparison reports zero rewrites. The base prepared SDK has fifteen reviewed bindings, including the `be_app`
data export, both `AddString` overloads, and BString construction/destruction.

On 2026-12-14, physical BeBox probes passed destruction of a GCC class derived
from BMessage through its primary BMessage pointer and a secondary GCC Tail
pointer (one derived destructor call and one object free per path). A separate
physical BeBox probe on 2026-12-14 called the translated native secondary
destructor slot using a synthetic Metrowerks-shaped table. It passed complete
versus deleting dispatch for flags `-1`, `0`, `1`, `2`, `-32768`, `65535`,
`65536`, and `65537`. BFile and
BDirectory probes reported 48-byte native secondary-base offsets for each,
with casts to the primary base and complete object passing. Shared-image
init/term passed: the add-on initializer ran, its export returned 42, and its
term hook ran on unload (`B_OK`). Cross-image exception handling passed
self-catch, both image directions, handling after unload, and unload/reload;
both unloads returned `B_OK`. The probes and outcomes are also recorded in the
project's `notes/verify-on-hardware.md`.

The install-time GCC-plugin prepass scans all SDK kits and, on the inspected
R5 SDK, adds 6,690 binding records across all 19 libraries to the fifteen base
bindings, for 6,705 total. It uses attributes for 6,187 C++ imports and records
503 exact C names without redundant attributes. Its report lists 2 aggregate
header scan failures, 176 ineligible declarations, 186 unresolved declarations,
and 8,673 unmatched provider export rows. The complete export manifest and
import archives still retain all 15,378 PEF export rows. All seven focused
direct PEFs and the five SDK-prepass probes pass on the physical BeBox and in
the emulator; the expanded SDK Media Kit direct link also passes on hardware.
The bindings target the
hash-matched R5 `libbe.so` (`433c375cc6648a4ad483c60074f9a81c6fbc99d52b123ab6deb9214fb35d0adc`)
and `libroot.so` (`52a4519c99b71b99f9bf5aa7e76d7b8692f872ea48747b1eb3d4649cbbdc10b8`).
Declarations without a generated binding continue through the compatibility
rewriter when needed; the report makes those gaps explicit. GCC-plugin binding
generation does not require Clang. The wrapper rejects
the installed stale `MakePEF`, which encoded `be_app` as a TVector import, and
accepts the source-built converter, which emits the manifest's data class.
The clean expanded SDK passed all five `test-beos-sdk.py` probes on the
physical BeBox: BMessage/BString/BFile/data calls, secondary-base RTTI, GUI
callbacks, and network/C/scoped-data/Media Kit imports in both header orders.
Each build had zero rewrite changes, and every run checked output and exit
status. The wrapper also validates header/provider hashes and exact exports. The compatibility
rewriter remains available for unresolved declarations and exports without
header matches.

## Provenance

The native C++ compiler changes were ported from `memson/retro68-beos`,
comparing base `862dd1e94144de5a5842f7a683870a098045a1eb` with tip
`2898e5d9d1db4e1ddaa537949088829d3402b239`. Destructor call lowering was
ported separately from commits `29a5c98c20` and `7e2474ac19`; this GCC port
emits 0 for ordinary destruction and 2 for virtual deleting-destructor calls.
The native BString flag test covers signed input values such as -1, which are
handled by the runtime bridge and are not emitted by these call-lowering paths.

Runtime sources were adapted from `memson/beos-powerpc-compiler`, commit
`a5ba158db15b73e5fc1ffeb417ba431e74f59cac`, files `runtime/beos-vtable.c`,
`runtime/beos-rtti.cc` and the slot resolver in `runtime/beos-crt0.s`.
Local adaptations include signed destructor dispatch, constant RTTI records,
cache locking and limits, C slot lookup, null-preserving casts, namespaced
class exclusions, and BeBox build/link integration.
