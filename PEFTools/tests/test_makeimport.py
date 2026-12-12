#!/usr/bin/env python3
"""Exercise MakeImport using a built host binary and a target binutils prefix."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def pef(strings, exports):
    count = len(exports)
    info = struct.pack(">14I", 0xffffffff, 0, 0xffffffff, 0, 0xffffffff,
                       0, 0, 0, 0, 56, 56, 56 + len(strings), 0, count)
    keys = b"".join(struct.pack(">I", length << 16) for _, length, _ in exports)
    records = b"".join(struct.pack(">IIh", (kind << 24) | offset, 0, 0)
                       for offset, _, kind in exports)
    loader = info + strings + bytes(4) + keys + records
    header = struct.pack(">4s4s4s5IHHI", b"Joy!", b"peff", b"pwpc",
                         1, 0, 0, 0, 0, 1, 0, 0)
    section = struct.pack(">6I4B", 0xffffffff, 0, len(loader), len(loader),
                          len(loader), 68, 4, 1, 0, 0)
    return header + section + loader


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("makeimport")
    parser.add_argument("tool_prefix")
    args = parser.parse_args()
    env = dict(os.environ, MAKEIMPORT_TOOL_PREFIX=args.tool_prefix)
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)

        def run(data, expected=None):
            source, output = root / "fixture.so", root / "fixture.a"
            source.write_bytes(data)
            output.unlink(missing_ok=True)
            result = subprocess.run([args.makeimport, str(source), str(output),
                                     "--no-cfrg"], env=env, capture_output=True)
            if expected is None:
                assert result.returncode == 1, result.stderr
                assert b"makeimport:" in result.stderr, result.stderr
                assert not output.exists()
            else:
                assert result.returncode == 0, result.stderr
                symbols = subprocess.check_output(
                    [args.tool_prefix + "nm", "-g", str(output)], text=True)
                names = {line.split()[-1] for line in symbols.splitlines()
                         if len(line.split()) >= 3}
                assert set(expected) <= names, (expected, names)

        # Packed and padded names, repeated aliases, a template label and a
        # final data name without a NUL terminator.
        strings = b"foo" + bytes(3) + b"bar<int>" + bytes(2) + b"last"
        exports = [(0, 3, 2), (6, 8, 2), (0, 3, 2), (16, 4, 1)]
        valid = pef(strings, exports)
        run(valid, ["foo", ".foo", "bar<int>", ".bar<int>", "last"])
        invalid = [b"", valid[:39], valid[:67], valid[:-1],
                   pef(strings, [(len(strings), 1, 2)]),
                   pef(strings, [(0, len(strings) + 1, 2)]),
                   pef(strings, [(0, 5, 2)])]
        for offset, value in [(68 + 48, 32), (68 + 52, 0xffffffff),
                              (68 + 44, 0xffffffff), (68 + 40, 0xffffffff),
                              (68 + 44, 55), (40 + 20, 0xffffffff)]:
            data = bytearray(valid)
            struct.pack_into(">I", data, offset, value)
            invalid.append(data)
        no_loader = bytearray(valid)
        no_loader[64] = 0
        invalid.append(no_loader)
        for data in invalid:
            run(data)

        listing = root / "exports.txt"
        listing.write_text("listed code\nvalue data\n")
        subprocess.run([args.makeimport, "--from-list", str(listing),
                        "listed.so", str(root / "listed.a")], env=env, check=True)
        print(f"PASS export names, --from-list and {len(invalid)} malformed inputs")


if __name__ == "__main__":
    main()
