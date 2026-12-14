#!/usr/bin/env python3
# Adapted from memson/beos-powerpc-compiler, a5ba158db15b73e5fc1ffeb417ba431e74f59cac.
"""Generate the Metrowerks signature database used by runtime/mw-rewrite.c.

The native rewriter runs under BeOS, where Python and c++filt are not
available, so the Metrowerks half of the mapping is precomputed here from
the R5 import libraries. Each line is

    <normalized signature>\t<Metrowerks symbol>\t<provider archive>

Usage:
    gen-mw-symbols.py OUTPUT [--manifest native-exports.json | --lib LIB...]

NM and CXXFILT may be set in the environment.  By default every .so.so
import library in the cross toolchain is included; --lib adds a library to
the default libbe/libroot set instead.
"""

import json
import os
import sys
import importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("mw_rewrite", os.path.join(HERE, "mw-rewrite.py"))
rewriter = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rewriter)


def report_duplicate_exports(path):
	with open(path, encoding="utf-8") as file:
		manifest = json.load(file)
	providers = {}
	for library, details in manifest.get("libraries", {}).items():
		for exported in details.get("exports", []):
			name = exported.get("name")
			if name:
				provider = "%s:%s[class=%s]" % (
					library, exported.get("member", ""), exported.get("class", "?"))
				providers.setdefault(name, set()).add(provider)
	duplicates = [(name, sorted(found)) for name, found in providers.items()
		if len(found) > 1]
	if duplicates:
		print("note: %d exact exports occur in multiple providers:" % len(duplicates),
			file=sys.stderr)
		for name, found in sorted(duplicates):
			print("  %s\t%s" % (name, ", ".join(found)), file=sys.stderr)


def main(argv):
	if len(argv) < 2:
		print(__doc__.strip(), file=sys.stderr)
		return 2
	output = argv[1]
	libs = None
	manifest = None
	i = 2
	while i < len(argv):
		if argv[i] == "--lib" and i + 1 < len(argv):
			if libs is None:
				libs = []
			libs.append(argv[i + 1])
			i += 2
		elif argv[i] == "--manifest" and i + 1 < len(argv):
			manifest = argv[i + 1]
			i += 2
		else:
			print("unknown option %s" % argv[i], file=sys.stderr)
			return 2
	if manifest is not None and libs is not None:
		print("gen-mw-symbols: choose --manifest or --lib, not both", file=sys.stderr)
		return 2
	if manifest is not None:
		database = rewriter.build_database_from_manifest(manifest)
		report_duplicate_exports(manifest)
	else:
		if libs is None:
			libs = rewriter.all_libraries()
		database = rewriter.build_database(libs)
	if not database:
		print("gen-mw-symbols: no symbols found", file=sys.stderr)
		return 1

	temporary = output + ".tmp"
	with open(temporary, "w") as file:
		for key in sorted(database):
			for symbol, provider in sorted(database[key]):
				file.write("%s\t%s\t%s\n" % (key, symbol, provider))
	os.replace(temporary, output)
	candidate_count = sum(len(candidates) for candidates in database.values())
	print("wrote %d signature keys and %d candidates -> %s" %
		(len(database), candidate_count, output))
	ambiguous = {key: candidates for key, candidates in database.items()
		if len(set(symbol for symbol, _ in candidates)) > 1}
	if ambiguous:
		print("warning: %d signatures have distinct MW candidates:" % len(ambiguous),
			file=sys.stderr)
		for key in sorted(ambiguous):
			for symbol, provider in sorted(ambiguous[key]):
				print("  %s\t%s\t%s" % (key, symbol, provider), file=sys.stderr)
	duplicates = []
	for key, candidates in database.items():
		by_symbol = {}
		for symbol, provider in candidates:
			by_symbol.setdefault(symbol, set()).add(provider)
		for symbol, providers in by_symbol.items():
			if len(providers) > 1:
				duplicates.append((key, symbol, sorted(providers)))
	if duplicates:
		print("note: %d signature/symbol pairs have multiple providers:" %
			len(duplicates), file=sys.stderr)
		for key, symbol, providers in sorted(duplicates):
			print("  %s\t%s\t%s" % (key, symbol, ", ".join(providers)),
				file=sys.stderr)
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
