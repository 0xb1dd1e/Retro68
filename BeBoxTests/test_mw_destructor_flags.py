#!/usr/bin/env python3
"""Check native BString destructor flags using an extracted libbe and its xMAP.

Run with /usr/bin/python3, which provides Unicorn on the project host.
The library is read only. No BeOS binary bytes are stored in this test.
"""

import argparse
from pathlib import Path
import re
import struct

from unicorn import Uc, UC_ARCH_PPC, UC_HOOK_CODE, UC_MODE_BIG_ENDIAN, UC_MODE_PPC32
from unicorn.ppc_const import (
    UC_PPC_REG_1, UC_PPC_REG_3, UC_PPC_REG_4, UC_PPC_REG_LR, UC_PPC_REG_PC,
)


def read_code(path):
    data = path.read_bytes()
    if data[:12] != b"Joy!peffpwpc":
        raise ValueError("Expected a PowerPC PEF library")
    count = struct.unpack_from(">H", data, 32)[0]
    for index in range(count):
        section = struct.unpack_from(">6I4B", data, 40 + index * 28)
        if section[6] == 0:
            offset, size = section[5], section[4]
            if offset + size > len(data):
                raise ValueError("Truncated PEF code section")
            return data[offset:offset + size]
    raise ValueError("PEF has no code section")


def read_symbols(path):
    symbols = {}
    for line in path.read_text().splitlines():
        match = re.match(r"^([0-9a-fA-F]+)\s+(PR|GL)\s+(\S+)", line)
        if match:
            symbols[match[3]] = int(match[1], 16)
    return symbols


def check_case(code, symbols, flag, deletes_object, null_object=False):
    code_base = 0x01000000
    object_address = 0 if null_object else 0x02000000
    buffer_address = 0x02001000
    stack_pointer = 0x03008000
    return_address = 0x04000000

    machine = Uc(UC_ARCH_PPC, UC_MODE_PPC32 | UC_MODE_BIG_ENDIAN)
    machine.mem_map(code_base, (len(code) + 4095) & ~4095)
    machine.mem_write(code_base, code)
    machine.mem_map(0x02000000, 0x2000)
    machine.mem_map(0x03000000, 0x10000)
    machine.mem_map(return_address, 0x1000)
    if object_address:
        # BString stores a character pointer after its buffer's size word.
        machine.mem_write(object_address, struct.pack(">I", buffer_address + 4))

    calls = []
    stubs = {
        code_base + symbols[".free"]: "buffer free",
        code_base + symbols[".__dl__FPv"]: "object delete",
    }

    def intercept_call(emulator, address, size, user_data):
        if address in stubs:
            calls.append((stubs[address], emulator.reg_read(UC_PPC_REG_3)))
            emulator.reg_write(UC_PPC_REG_PC, emulator.reg_read(UC_PPC_REG_LR))

    machine.hook_add(UC_HOOK_CODE, intercept_call)
    machine.reg_write(UC_PPC_REG_1, stack_pointer)
    machine.reg_write(UC_PPC_REG_3, object_address)
    machine.reg_write(UC_PPC_REG_4, flag & 0xffffffff)
    machine.reg_write(UC_PPC_REG_LR, return_address)
    machine.emu_start(code_base + symbols[".__dt__7BStringFv"],
                      return_address, count=256)

    expected = [] if null_object else [("buffer free", buffer_address)]
    if object_address and deletes_object:
        expected.append(("object delete", object_address))
    if calls != expected:
        raise AssertionError(f"flag {flag}, null={null_object}: {calls} != {expected}")
    if (machine.reg_read(UC_PPC_REG_PC) != return_address
            or machine.reg_read(UC_PPC_REG_1) != stack_pointer
            or machine.reg_read(UC_PPC_REG_3) != object_address):
        raise AssertionError("Destructor did not return with the expected ABI state")
    print(f"PASS flag={flag} null={null_object} "
          f"buffer_frees={len(expected) > 0:d} object_deletes={len(expected) == 2:d}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("libbe", type=Path)
    parser.add_argument("--map", type=Path, dest="symbol_map",
                        help="Defaults to <libbe>.xMAP")
    args = parser.parse_args()
    code = read_code(args.libbe)
    symbols = read_symbols(args.symbol_map or Path(str(args.libbe) + ".xMAP"))
    for name in (".__dt__7BStringFv", ".free", ".__dl__FPv"):
        if name not in symbols or symbols[name] >= len(code):
            raise ValueError(f"Missing or invalid code symbol {name}")
    # -1, 0 and 1 cover the sign boundary. 2 covers our current deleting
    # call convention. The extra cases check the signed-halfword boundary.
    for flag, deletes_object in ((-1, False), (0, False), (1, True), (2, True),
                                 (0x8000, False), (0xffff, False),
                                 (0x10000, False), (0x10001, True)):
        check_case(code, symbols, flag, deletes_object)
    for flag in (-1, 0, 1):
        check_case(code, symbols, flag, False, null_object=True)


if __name__ == "__main__":
    main()
