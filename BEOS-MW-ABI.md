# Experimental Metrowerks ABI bridge

The BeOS GCC 16 target supports an opt-in compiler/runtime bridge through
`-fmetrowerks-abi`. Ordinary GCC compilation and linking retain the existing
ABI. The bridge is experimental. A libbe application has not been run with
this port, and native import-name translation remains to be integrated.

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
of merely dropping `_Z` generated invalid digit-leading labels. A separate
import-name translator is needed for references to native libraries.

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
single-inheritance table and the bridge’s constant RTTI records.

```sh
cmake --build HOST_BUILD --target BeOSMWRuntimeTest
ctest --test-dir HOST_BUILD -R '^BeOSMW.Runtime$' --output-on-failure
```

The separate native instruction test requires an extracted libbe and its
matching symbol map. See `BeBoxTests/README.md`.

GCC target tests cover native/derived BMessage layout, ordinary and namespaced
GCC classes, valid Itanium labels, destructor arguments, failed pointer and
reference casts, casts to void, and rejection of native virtual inheritance.
The source tests compiled and assembled at `-O0` and `-O2` with the scratch
compiler. Their dump assertions were checked directly because DejaGnu was
unavailable. Default `cxx_basic` and `cxx_exceptions` assembly matched the
installed compiler at both optimization levels. Both programs linked and
converted to PEF with the option enabled. These PEFs were not executed.

The host runtime test passed under AddressSanitizer and UndefinedBehaviorSanitizer.
The BeOS runtime library built through the target CMake configuration.
Installed tools were not replaced. A full Mac compiler rebuild remains pending.

## Remaining work

Native import-name translation, header preparation and an actual libbe
application test remain prerequisites for fieldapp. The recognized base-class
metadata comes from the upstream R5 implementation and needs verification
against our headers and binaries before relying on its full class coverage.

Virtual inheritance from recognized native bases is rejected. The bridge
therefore does not implement negative-flag virtual-base destruction rules.
Its Itanium RTTI records model the primary single-inheritance hierarchy. They do
not yet describe every secondary base of multiply inherited native classes.
Successful native and translated multiple-inheritance casts need additional
coverage. The current native name/base-list walker does not implement the
full C++ ambiguity and access rules.

Shared images, runtime unloading and cross-image exception handling are later
integration steps. They have not been validated by the tests above.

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
