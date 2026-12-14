# MakeImport regression test

Set `RETRO68_SOURCE_ROOT` to this checkout, `RETRO68_BUILD_DIR` to the host
build directory, and `BEOS_TOOL_PREFIX` to the target binutils tool prefix.
Then run:

```sh
: "${RETRO68_SOURCE_ROOT:?set this to the Retro68 source checkout}"
: "${RETRO68_BUILD_DIR:?set this to the host build directory}"
: "${BEOS_TOOL_PREFIX:?set this to the target binutils tool prefix}"
python3 "$RETRO68_SOURCE_ROOT/PEFTools/tests/test_makeimport.py" \
    "$RETRO68_BUILD_DIR/PEFTools/MakeImport" "$BEOS_TOOL_PREFIX"
```

The test builds import archives using actual assembler, linker and archiver
executables, checks their symbols with nm, and exercises packed names, padded
names, duplicate aliases, template labels, a final name without a terminator,
and invalid container/table/string ranges. It also checks `--from-list`.
Fixtures and output archives are created in a temporary directory.

The name-length change follows `memson/retro68-beos` commit `2898e5d9d1`.
The previous MakeImport fails the padded-name fixture during assembly.
