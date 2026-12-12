#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 6 ]; then
    echo "usage: $0 TOOLCHAIN GCC_BUILD RETROBEOSINIT_DIR MAKEPEF MAKEIMPORT OUTPUT_DIR" >&2
    exit 2
fi
toolchain=$(cd "$1" && pwd)
gcc_build=$(cd "$2" && pwd)
runtime_dir=$(cd "$3" && pwd)
make_pef=$(cd "$(dirname "$4")" && pwd)/$(basename "$4")
make_import=$(cd "$(dirname "$5")" && pwd)/$(basename "$5")
output=$6
libgcc="$gcc_build/powerpc-be-beos/libgcc/libgcc.a"
ar="$toolchain/bin/powerpc-be-beos-ar"
gxx="$toolchain/bin/powerpc-be-beos-g++"

for path in "$libgcc" "$ar" "$gxx" "$make_pef" "$make_import"; do
    [ -e "$path" ] || { echo "build-beos-unwinder: missing $path" >&2; exit 1; }
done
if [ -e "$output/libunwind.so" ] || [ -e "$output/libunwind.so.so" ]; then
    echo "build-beos-unwinder: output already contains an unwinder" >&2
    exit 1
fi
mkdir -p "$output"
output=$(cd "$output" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/retro68-unwinder.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/noeh" "$work/objects"

cp "$libgcc" "$work/noeh/libgcc.a"
"$ar" d "$work/noeh/libgcc.a" unwind-dw2.o unwind-dw2-fde.o \
    unwind-c.o unwind-sjlj.o
(cd "$work/objects" && "$ar" x "$libgcc" unwind-dw2.o \
    unwind-dw2-fde.o unwind-c.o unwind-sjlj.o)

"$gxx" -mcpu=603e -fno-exceptions -fno-rtti -shared \
    -L"$work/noeh" -L"$runtime_dir" \
    -Wl,-bnogc,-bexpall,-e,beos_lib_init,-u,beos_lib_term \
    "$work"/objects/*.o -lretrobeosinit -lroot \
    -o "$work/libunwind.xcoff"
"$make_pef" -beos -shared "$work/libunwind.xcoff" \
    -o "$output/libunwind.so"
MAKEIMPORT_TOOL_PREFIX="$toolchain/bin/powerpc-be-beos-" \
    "$make_import" "$output/libunwind.so" "$output/libunwind.so.so" \
    --no-cfrg
printf 'INPUT ( libunwind.so.so )\n' > "$output/libunwind.a"
cp "$work/noeh/libgcc.a" "$output/libgcc.a"
echo "Built shared BeOS unwinder in $output"
