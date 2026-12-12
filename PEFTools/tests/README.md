# MakeImport regression test

Run with the host MakeImport binary and a full path to the target binutils
prefix. For example, from the repository root,

```sh
python3 PEFTools/tests/test_makeimport.py \
    /tmp/retro68-makeimport-build/PEFTools/MakeImport \
    /home/biddle/builds/retro68-libbe-bebox/toolchain/bin/powerpc-be-beos-
```

The test builds import archives using actual assembler, linker and archiver
executables, checks their symbols with nm, and exercises packed names, padded
names, duplicate aliases, template labels, a final name without a terminator,
and invalid container/table/string ranges. It also checks `--from-list`.
Fixtures and output archives are created in a temporary directory.

The name-length change follows memsom’s Retro68 commit `2898e5d9d1`.
The previous MakeImport fails the padded-name fixture during assembly.
