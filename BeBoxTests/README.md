# BeBoxTests: testing the BeOS R5 / BeBox target

Test programs for the `powerpc-be-beos` toolchain. They are built with the BeBox
compiler, copied to a BeOS machine (a real BeBox, or an emulator) and run there;
the output is compared with a stored expected output. They are registered with
`ctest` as `BeBox.<name>`.

If you only want to check that the toolchain works on your machine, read
"Quick start" and stop.

## What is tested

The host CMake test `BeOSMW.Runtime` covers the experimental compiler/runtime
bridge, including primary and secondary destructor flags `-1`, `0` and `1`,
offset-four objects, RTTI and concurrent construction. See `BEOS-MW-ABI.md`
for build instructions and current limitations.

The separate host test `test_mw_destructor_flags.py` executes the extracted
Metrowerks `BString` destructor in Unicorn’s PowerPC emulator. Set
`RETRO68_SOURCE_ROOT` to this checkout and `BEOS_LIBBE` to the extracted
library, then run it with the matching `.xMAP` file:

```sh
: "${RETRO68_SOURCE_ROOT:?set this to the Retro68 source checkout}"
: "${BEOS_LIBBE:?set this to the extracted libbe.so file}"
python3 "$RETRO68_SOURCE_ROOT/BeBoxTests/test_mw_destructor_flags.py" "$BEOS_LIBBE"
```

Use `--map PATH` if the symbol map is elsewhere. The host Python interpreter
must provide Unicorn. No BeOS library bytes are included in the test.
This test runs separately from the target CTest cases below.

For a non-null BString with an owned character buffer, flags `-1` and `0`
free the buffer without deleting the object, while `1` destroys and deletes
the object. Flag `2` is checked because our experimental compiler uses it
for deleting calls. Additional cases check signed-halfword boundaries and
null objects. The test intercepts `free` and operator delete and checks their
arguments and call counts. It validates native destructor instructions in
emulation, without running BeOS or testing the real allocator or hardware.

| Test | Covers |
|---|---|
| `hello` | C program, default link (`powerpc-be-beos-gcc hello.c`), `argc` |
| `stdio` | newlib stdio on libroot: `printf`, `fprintf(stderr)`, `fopen`/`fgets`/`remove`, `malloc` |
| `atexit` | `atexit` handlers run after `main` |
| `flush` | stdio is flushed at exit even without a final newline; handlers run in reverse order |
| `cxx_basic` | C++ global constructor and destructor, virtual calls, `new`/`delete`, `new[]` |
| `cxx_exceptions` | exceptions with stack unwinding, `std::string`, `std::vector` |
| `abi_types` | sizes and signedness of `dev_t`, `ino_t`, `off_t`, `nlink_t`, `time_t`, ... against BeOS's headers |
| `fseek` | `fseek`/`ftell`/`fseeko`/`ftello`, 64-bit offsets beyond 4 GiB (seek only; nothing is written there) |
| `time` | `time()`, `gettimeofday()`, `gmtime()`, `mktime()` (4-byte `time_t`) |

These `ctest` cases exercise the default GCC ABI and do not include the
experimental native C++ workflow. A separate emulator run has loaded `libbe`
and run a small `BApplication` with a `BWindow` and `BView`; see
`BEOS-MW-ABI.md` and `tools/README.md`.
Shared-image lifecycle and cross-image exception handling remain experimental
and are tracked separately from this default-ABI suite.

The manual experimental BeOS fixtures in `src/` include
`mw_native_secondary_rtti.cpp` (native `BFile` secondary-base casts) and
`mw_exceptions_cross.cpp` (cross-image exceptions through add-on unload/reload),
plus `mw_destructor_paths.cpp` (GCC-derived BMessage destruction through a
primary native and secondary GCC base), `mw_native_metadata.cpp` (BFile and
BDirectory native secondary-base offsets and casts), and
`mw_native_secondary_destructor.cpp` (signed flag dispatch through a translated
native secondary destructor slot using a synthetic Metrowerks-shaped table).
They are not registered in the default `ctest` suite; build them with the
experimental workflow described in `tools/README.md`.

To reproduce the secondary destructor check on a live BeBox session:

```sh
: "${RETRO68_SOURCE_ROOT:?set this to the Retro68 source checkout}"
: "${RETRO68_TOOLCHAIN:?set this to the installed BeBox toolchain}"
: "${BEOS_SDK_ROOT:?set this to the prepared R5 SDK}"
: "${RETRO68_BUILD_DIR:?set this to a writable output directory}"
: "${BEBOX_TOOLS:?set this to the BeBox project tools directory}"
python3 "$RETRO68_SOURCE_ROOT/tools/beos-cxx.py" \
    --sdk "$BEOS_SDK_ROOT" --toolchain "$RETRO68_TOOLCHAIN" -- \
    "$RETRO68_SOURCE_ROOT/BeBoxTests/src/mw_native_secondary_destructor.cpp" \
    -o "$RETRO68_BUILD_DIR/beos-mw-native-secondary-destructor.pef"
python3 "$BEBOX_TOOLS/bebox_session.py" run --timeout 20 \
    "mkdir -p /boot/home/retro68-tests"
python3 "$BEBOX_TOOLS/bebox_xfer.py" cp \
    "$RETRO68_BUILD_DIR/beos-mw-native-secondary-destructor.pef" \
    bebox:/boot/home/retro68-tests/
python3 "$BEBOX_TOOLS/bebox_session.py" run --timeout 40 \
    "chmod +x /boot/home/retro68-tests/beos-mw-native-secondary-destructor.pef && /boot/home/retro68-tests/beos-mw-native-secondary-destructor.pef"
```

Expected output: `secondary-dtor PASS flags=-1,0,1,2,-32768,65535,65536,65537`.

## What you need

1. **The toolchain, built with BeBox support**, and its `bin` directory on your `PATH`:

       : "${RETRO68_SOURCE_ROOT:?set this to the Retro68 source checkout}"
       : "${RETRO68_BUILD_DIR:?set this to the build directory}"
       mkdir -p "$RETRO68_BUILD_DIR"
       cd "$RETRO68_BUILD_DIR"
       "$RETRO68_SOURCE_ROOT/build-toolchain.bash" --bebox

   (add `--no-68k --no-ppc` to build only the BeBox part). This builds
   `powerpc-be-beos-gcc`/`g++`, the libraries, the import library for libroot
   (`libroot.a`, made from `ImportLibraries/BeOS/libroot.exports`), and the
   tests in `build-target-bebox/BeBoxTests/`.

2. **A BeOS R5 machine on the network** with the FTP and telnet servers enabled
   (Preferences, Network, FTP and Telnet), for example a BeBox. A user account
   with a password. The tests copy their programs to
   `/boot/home/retro68-tests/` (created if missing; the programs stay there so
   you can run them by hand) and run them with `bash`.

3. **Python 3** on the host (standard library only).

## Quick start

    export BEBOX_HOST=192.168.77.2        # address of the BeOS machine
    export BEBOX_USER=<login>
    export BEBOX_PASSWORD=<password>      # environment only, never a command line
    : "${RETRO68_BUILD_DIR:?set this to the build directory}"
    cd "$RETRO68_BUILD_DIR/build-target-bebox"
    ctest

Expected: `100% tests passed out of 6` (about 5 seconds per test, mostly
telnet start-up). If the machine cannot be reached or no login is given, the
tests show as **Skipped**, not failed, so the suite is also safe to run on
machines without a BeBox.

Useful options:

    ctest -R cxx                          # only some tests
    ctest --output-on-failure             # show the program's output on failure
    cmake . -DBEBOX_TEST_HOST=10.0.0.5    # same as BEBOX_HOST, remembered in the build
    cmake . -DBEBOX_TEST_REMOTE_DIR=/boot/home/tmp

### With an emulator

Any emulator that runs BeOS R5 with networking works, as long as it forwards
the guest's FTP (21) and telnet (23) ports to the host:

    cmake . -DBEBOX_TEST_HOST=127.0.0.1 \
            -DBEBOX_TEST_FTP_PORT=2121 -DBEBOX_TEST_TELNET_PORT=2323
    ctest

### One program by hand

    : "${RETRO68_SOURCE_ROOT:?set this to the Retro68 source checkout}"
    : "${RETRO68_BUILD_DIR:?set this to the build directory}"
    python3 "$RETRO68_SOURCE_ROOT/BeBoxTests/run_on_beos.py" \
        --binary "$RETRO68_BUILD_DIR/build-target-bebox/BeBoxTests/hello.pef" \
        --expected "$RETRO68_SOURCE_ROOT/BeBoxTests/expected/hello.txt" --show

`run_on_beos.py --help` lists all options. Exit status 0 is a pass, 1 a
failure (the output and the expected text are printed), 77 a skip.

## Adding a test

1. Put the source in `src/` and the exact expected output (standard output and
   standard error merged, as the program prints it) in `expected/<name>.txt`.
2. Add `add_beos_test(<name> <source>)` to `CMakeLists.txt`.
3. Run it on a real machine once and check the output by eye before storing it
   as the expected text.

Programs must be deterministic and must not read input. They run in
`/boot/home/retro68-tests/` with no arguments, so `argc` is 1.

## Troubleshooting

| Symptom | Cause |
|---|---|
| `cannot find -lroot` while building | `libroot.a` was not installed: run `build-toolchain.bash --bebox`, or `MAKEIMPORT_TOOL_PREFIX=powerpc-be-beos- MakeImport --from-list ImportLibraries/BeOS/libroot.exports libroot.so <prefix>/powerpc-be-beos/lib/libroot.a` |
| every test Skipped | no `BEBOX_USER`, or the machine is not reachable on FTP/telnet |
| `FAIL`, output is empty or the program is not found | the program was not marked executable, or the machine's FTP server is read-only for your account |
| the program does not start and the loader complains about an unresolved symbol | the import library lacks a function the program uses; add it to `ImportLibraries/BeOS/libroot.exports` (only names that `libroot.so` exports) |
| telnet times out | raise `--timeout` (first telnet login on a BeBox can take several seconds) |

## The same kind of test on the other Retro68 platforms

Retro68's other targets have a test suite too, `AutomatedTests/`. It works the
same way (build, run, compare) but starts classic Mac programs through
`LaunchAPPL`:

| Platform | Directory | Build directory | Run | What runs the program |
|---|---|---|---|---|
| 68K Mac | `AutomatedTests/` | `build-target` | `ctest` | `LaunchAPPL` with an emulator (`classic`) |
| classic PowerPC Mac | `AutomatedTests/` | `build-target-ppc` | `ctest` | `LaunchAPPL` |
| Carbon | `AutomatedTests/` | `build-target-carbon` | `ctest` | `LaunchAPPL` (`carbon`) |
| BeOS / BeBox | `BeBoxTests/` | `build-target-bebox` | `ctest` | `run_on_beos.py` (FTP + telnet) |

Test names carry the platform as a prefix (`M68K.`, `PPC.`, `Carbon.`,
`BeBox.`), so a combined run can be filtered with `ctest -R '^BeBox\.'`.
The Mac suites are described in the main `README.md`, "The Test Suite".
