#!/usr/bin/env python3
# Adapted from memsom/beos-powerpc-compiler, a5ba158db15b73e5fc1ffeb417ba431e74f59cac.
"""Generate the Metrowerks signature database used by runtime/mw-rewrite.c.

The native rewriter runs under BeOS, where Python and c++filt are not
available, so the Metrowerks half of the mapping is precomputed here from
the R5 import libraries.  Each line is

    <normalized demangled signature>\t<Metrowerks symbol>

Usage:
    gen-mw-symbols.py OUTPUT [--lib LIB]...

NM and CXXFILT may be set in the environment.  By default every .so.so
import library in the cross toolchain is included; --lib adds a library to
the default libbe/libroot set instead.
"""

import os
import sys
import importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("mw_rewrite", os.path.join(HERE, "mw-rewrite.py"))
rewriter = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rewriter)


def main(argv):
	if len(argv) < 2:
		print(__doc__.strip(), file=sys.stderr)
		return 2
	output = argv[1]
	libs = None
	i = 2
	while i < len(argv):
		if argv[i] == "--lib" and i + 1 < len(argv):
			if libs is None:
				libs = []
			libs.append(argv[i + 1])
			i += 2
		else:
			print("unknown option %s" % argv[i], file=sys.stderr)
			return 2
	if libs is None:
		libs = rewriter.all_libraries()

	database = rewriter.build_database(libs)
	if not database:
		print("gen-mw-symbols: no symbols found", file=sys.stderr)
		return 1

	temporary = output + ".tmp"
	with open(temporary, "w") as file:
		for key in sorted(database):
			file.write("%s\t%s\n" % (key, database[key]))
	os.replace(temporary, output)
	print("wrote %d signatures -> %s" % (len(database), output))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
