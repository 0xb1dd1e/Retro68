#!/usr/bin/env python3
# Adapted from memsom/beos-powerpc-compiler, a5ba158db15b73e5fc1ffeb417ba431e74f59cac.
"""Demangle Metrowerks CodeWarrior PowerPC C++ symbols.

This is a small, self-contained implementation of the CodeWarrior mangling
scheme used by BeOS PowerPC (the scheme described in the Be Newsletter and
based on Apple's MPW PowerPC ABI).  It is used by mw-report.py to audit the
symbols exported by the R5 libraries.

Usage:
    mw-demangle.py SYMBOL
    mw-demangle.py -            # one symbol per line on stdin
    mw-demangle.py --test

The grammar follows the observed libbe names and the reference demangler in
m2c (m2c/demangle_codewarrior.py), without copying its code:

    name        := <base> "__" [ <qualified-name> ] [ <type> ]
    name        := <len> <chars>            # class/namespace or template
    type        := term+
    term        := "C" | "P" | "R" | "S" | "U" | "A" <digits> "_"
                 | "F" param* [ "_" type ]
                 | "Q" <count> <name>+
                 | <digits> <chars>       # class type
                 | "v" "b" "c" "s" "i" "l" "x" "w" "f" "d" "r" "e"
                 | "&" <symbol>
"""

import sys

PRIMITIVES = {
    "v": "void",
    "b": "bool",
    "c": "char",
    "s": "short",
    "i": "int",
    "l": "long",
    "x": "long long",
    "w": "wchar_t",
    "f": "float",
    "d": "double",
    "r": "long double",
    "e": "...",
}

OPS = {
    "__nw": " new",
    "__nwa": " new[]",
    "__dl": " delete",
    "__dla": " delete[]",
    "__pl": "+",
    "__mi": "-",
    "__ml": "*",
    "__dv": "/",
    "__md": "%",
    "__er": "^",
    "__adv": "/=",
    "__ad": "&",
    "__or": "|",
    "__co": "~",
    "__nt": "!",
    "__as": "=",
    "__lt": "<",
    "__gt": ">",
    "__apl": "+=",
    "__ami": "-=",
    "__amu": "*=",
    "__amd": "%=",
    "__aer": "^=",
    "__aad": "&=",
    "__aor": "|=",
    "__ls": "<<",
    "__rs": ">>",
    "__ars": ">>=",
    "__als": "<<=",
    "__eq": "==",
    "__ne": "!=",
    "__le": "<=",
    "__ge": ">=",
    "__aa": "&&",
    "__oo": "||",
    "__pp": "++",
    "__mm": "--",
    "__cl": "()",
    "__vc": "[]",
    "__rf": "->",
    "__cm": ",",
    "__rm": "->*",
}

NONTERMINATING = set("CPRSUA")
DIGITS = set("-0123456789")


class ParseError(ValueError):
    pass


class Reader:
    def __init__(self, text):
        self.text = text
        self.pos = 0

    def peek(self, n=1):
        return self.text[self.pos:self.pos + n]

    def read(self, n):
        value = self.text[self.pos:self.pos + n]
        if len(value) != n:
            raise ParseError("unexpected end of symbol")
        self.pos += n
        return value

    def at_end(self):
        return self.pos >= len(self.text)


def parse_name(reader):
    """Parse a length-prefixed name (possibly with <template,args>)."""
    number = ""
    while reader.peek() in DIGITS and reader.peek() != "":
        number += reader.read(1)
    if number == "":
        raise ParseError("expected name length")
    length = int(number)
    if length < 0:
        raise ParseError("negative name length")
    name = reader.read(length)
    if "<" not in name:
        return name
    if not name.endswith(">"):
        raise ParseError("unterminated template name")
    base, _, params = name.partition("<")
    params = params[:-1]
    inner = Reader(params)
    args = []
    while True:
        args.append(str(parse_type(inner)))
        if inner.at_end():
            break
        sep = inner.read(1)
        if sep == ",":
            continue
        raise ParseError("bad template parameter separator")
    return base + "<" + ", ".join(args) + ">"


def parse_term(reader):
    if reader.at_end():
        raise ParseError("unexpected end of type")

    if reader.peek() in DIGITS:
        return parse_name(reader)

    kind = reader.read(1)

    if kind in PRIMITIVES:
        return PRIMITIVES[kind]
    if kind == "C":
        return "const"
    if kind == "P":
        return "*"
    if kind == "R":
        return "&"
    if kind == "S":
        return "signed"
    if kind == "U":
        return "unsigned"
    if kind == "A":
        dim = ""
        while reader.peek() != "_":
            dim += reader.read(1)
        reader.read(1)
        return "[" + dim + "]"
    if kind == "Q":
        count_text = reader.read(1)
        if not count_text.isdigit():
            raise ParseError("bad qualified-name count")
        names = [parse_name(reader) for _ in range(int(count_text))]
        return "::".join(names)
    if kind == "F":
        params = []
        while reader.peek() not in ("", "_", ",", ">"):
            params.append(str(parse_type(reader)))
        result = None
        if reader.peek() == "_":
            reader.read(1)
            result = str(parse_type(reader))
        text = "(" + ", ".join(params) + ")"
        if result:
            text = result + " (*) " + text
        return text
    if kind == "M":
        if reader.peek() in DIGITS:
            owner = parse_name(reader)
        else:
            owner = str(parse_term(reader))
        target = str(parse_type(reader))
        return owner + "::* " + target
    if kind == "&":
        return "&" + str(parse_symbol(reader))

    raise ParseError("unknown type code %r" % kind)


def parse_type(reader):
    terms = []
    while True:
        terms.append(parse_term(reader))
        if reader.at_end():
            break
        if reader.peek() in (",", ">"):
            break
        # A primitive or non-terminating term ends the type unless it is a
        # modifier (const/pointer/reference/signed/unsigned/array).
        if terms[-1] == "const":
            continue
        if terms[-1] in ("*", "&", "signed", "unsigned") or terms[-1].startswith("["):
            continue
        break
    return " ".join(reversed(terms)).strip()


def split_base_name(text):
    """Find the "name__" prefix that precedes the class and type."""
    depth = 0
    i = 0
    while i < len(text) - 2:
        char = text[i]
        if char == "<":
            depth += 1
        elif char == ">":
            depth -= 1
        elif char == "_" and text[i + 1] == "_" and depth == 0:
            look = text[i + 2:i + 4]
            if look == "":
                return text, ""
            if look[0] in "CFQ0123456789":
                return text[:i], text[i + 2:]
            if look[0] in "st" and look in ("si", "st"):
                # __sinit_/__sterm_ static constructor forms.
                return text[:i], text[i + 2:]
        i += 1
    return text, ""


def parse_symbol(reader):
    text = reader.text[reader.pos:]
    base, rest = split_base_name(text)
    if rest == "":
        return base
    reader.pos = len(text) - len(rest)

    first = parse_type(reader) if not reader.at_end() else ""

    # A function's mangled tail is <class-type> <function-type>.  An operator
    # or a free function has only the function type.
    if first.startswith("(") or "(*) " in first:
        names = [base]
        signature = first
    elif reader.at_end():
        # A data symbol: <class-type> only.
        if base == "__vt__":
            return "vtable for " + first
        return first + "::" + base
    else:
        signature = parse_type(reader)
        names = first.split("::")
        names.append(base)

    return format_symbol(names, signature)


def format_symbol(names, signature):
    # __ct/__dt take the class name; operators get their source spelling.
    if len(names) >= 2 and names[-1] == "__ct":
        names = names[:-1]
        names.append(names[-1])
    elif len(names) >= 2 and names[-1] == "__dt":
        names = names[:-1]
        names.append("~" + names[-1])
    elif names[-1] in OPS:
        names[-1] = "operator" + OPS[names[-1]]

    name = "::".join(names)

    const = False
    if signature.endswith(" const"):
        const = True
        signature = signature[:-6]
    if signature:
        result = name + " " + signature
    else:
        result = name
    if const:
        result += " const"
    return result


def demangle(mangled):
    try:
        return parse_symbol(Reader(mangled))
    except (ParseError, ValueError):
        return None


def main(argv):
    if len(argv) == 2 and argv[1] == "--test":
        return run_tests()
    if len(argv) == 2 and argv[1] == "-":
        for line in sys.stdin:
            line = line.strip()
            if line:
                print(demangle(line) or line)
        return 0
    if len(argv) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    result = demangle(argv[1])
    print(result if result is not None else argv[1])
    return 0


def run_tests():
    cases = [
        ("get__6FoobarFi", "Foobar::get (int)"),
        ("__ct__10FooBarFoosFP7ArgPtrsUsPCc",
         "FooBarFoos::FooBarFoos (ArgPtrs *, short unsigned, char const *)"),
        ("__dt__10FooBarFoosFv", "FooBarFoos::~FooBarFoos (void)"),
        ("__eq__3FooCFRC3Foo", "Foo::operator== (Foo const &) const"),
        ("__dl__FPv", "operator delete (void *)"),
        ("__nw__FUl", "operator new (long unsigned)"),
        ("AddInt32__8BMessageFPCcl", "BMessage::AddInt32 (char const *, long)"),
        ("FindInt32__8BMessageCFPCcPl",
         "BMessage::FindInt32 (char const *, long *) const"),
        ("foo__3BarFv", "Bar::foo (void)"),
    ]
    failures = 0
    for mangled, expected in cases:
        actual = demangle(mangled)
        if actual != expected:
            print("FAIL %s\n  got:      %r\n  expected: %r"
                  % (mangled, actual, expected))
            failures += 1
    print("%d/%d test cases passed" % (len(cases) - failures, len(cases)))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
