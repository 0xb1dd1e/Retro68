#!/usr/bin/env python3
# Adapted from memson/beos-powerpc-compiler, a5ba158db15b73e5fc1ffeb417ba431e74f59cac.
"""Rewrite GCC C++ names in an XCOFF object to Metrowerks names.

The BeOS libraries export Metrowerks-mangled C++ symbols.  Instead of
teaching GCC the mangling, this tool reads a GCC XCOFF object, finds the
Itanium-mangled undefined symbols, demangles them with c++filt, looks up the
equivalent Metrowerks symbol (demangled with mw-demangle.py) and rewrites
the XCOFF symbol table.  Relocations refer to symbol table indexes, so they
need no changes.

Usage:
    mw-rewrite.py INPUT.o OUTPUT.o --database signatures.txt [--report] [--strict]

The signature database is generated from the import archives for the SDK
being used. It accepts legacy two-column rows and candidate rows of the form
<normalized signature> TAB <Metrowerks symbol> TAB <provider>. Ambiguous
matches are reported and left unchanged; --strict makes them fatal. NM and
CXXFILT may be set in the environment.
"""

import glob
import json
import os
import re
import struct
import subprocess
import sys
import importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("mw", os.path.join(HERE, "mw-demangle.py"))
mw = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(mw)

DEFAULT_PREFIX = os.environ.get("MW_PREFIX") or os.path.join(
	os.path.dirname(HERE), "build", "toolchain")
DEFAULT_LIBS = [
	os.path.join(DEFAULT_PREFIX, "powerpc-be-beos", "lib", "libbe.so.so"),
	os.path.join(DEFAULT_PREFIX, "powerpc-be-beos", "lib", "libroot.so.so"),
]
LIB_SUFFIX = ".so.so"


def library_dir():
	return os.path.join(DEFAULT_PREFIX, "powerpc-be-beos", "lib")


def signature_database_path():
	return os.path.join(library_dir(), "mw-symbols.txt")


def all_libraries():
	libs = sorted(glob.glob(os.path.join(library_dir(), "*" + LIB_SUFFIX)))
	return libs or list(DEFAULT_LIBS)


def load_database(path):
	database = {}
	with open(path, encoding="utf-8") as file:
		for line in file:
			fields = line.rstrip("\n").split("\t")
			if len(fields) >= 2 and fields[0] and fields[1]:
				key, symbol = fields[:2]
				provider = fields[2] if len(fields) >= 3 else "(legacy database)"
				candidate = (symbol, provider)
				if candidate not in database.setdefault(key, []):
					database[key].append(candidate)
	return database

def demangle_itanium(name):
	cxxfilt = os.environ.get("CXXFILT", "c++filt")
	output = subprocess.run([cxxfilt, name], capture_output=True, text=True)
	if output.returncode != 0:
		return None
	result = output.stdout.strip()
	if result == "" or result == name:
		return None
	return result


REPLACEMENTS = [
	("intunsigned", "unsignedint"),
	("longlongunsigned", "unsignedlonglong"),
	("longunsigned", "unsignedlong"),
	("shortunsigned", "unsignedshort"),
	("charunsigned", "unsignedchar"),
	("intsigned", "signedint"),
	("charsigned", "signedchar"),
	("longlongsigned", "signedlonglong"),
	("longsigned", "signedlong"),
	("shortsigned", "signedshort"),
]


def normalize(text):
	text = re.sub(r"\s+", "", text)
	text = text.replace("(void)", "()")
	# Metrowerks renders an array pointer as char[64]*; GCC/Itanium
	# demangles it as char (*) [64].  Normalize both to char[64]*.
	text = re.sub(r"\(\*\)\[([0-9]+)\]", r"[\1]*", text)
	# The Metrowerks demangler emits an extra '*' after a function pointer
	# type (filter_result (*)(...)*); GCC emits only the pointer itself.
	text = text.replace(")*", ")")
	for old, new in REPLACEMENTS:
		text = text.replace(old, new)
	return text


def signature_variants(demangled):
	# c++filt describes Itanium secondary-base thunks as
	# "non-virtual thunk to Class::method(...)"; the MW libraries export
	# the method itself, so try the signature without the prefix first.
	for prefix in ("non-virtual thunk to ", "virtual thunk to "):
		if demangled.startswith(prefix):
			yield normalize(demangled[len(prefix):])
			break
	yield normalize(demangled)
	head = demangled.split("(", 1)[0]
	if "operator" not in head and " " in head:
		# c++filt includes the return type for template instantiations.
		yield normalize(demangled.rsplit(" ", 1)[1])


INSTANTIATE_SUFFIX = "::Instantiate(BMessage*)"


def instantiate_name(demangled):
	"""Return the Metrowerks name for a static BArchivable::Instantiate.

	BeOS finds add-on classes by scanning loaded images for
	``Instantiate__<len><class>FP8BMessage``.  The archive's class name
	comes from the translated Metrowerks type_info, so the definition
	has to be exported under that name.
	"""
	if not demangled.endswith(INSTANTIATE_SUFFIX):
		return None
	class_name = demangled[:-len(INSTANTIATE_SUFFIX)]
	if not class_name or "::" in class_name or "<" in class_name:
		# Nested classes need the full Metrowerks Q mangling; leave
		# those alone until something needs them.
		return None
	if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", class_name):
		return None
	return "Instantiate__%d%sFP8BMessage" % (len(class_name), class_name)


def build_database(libs):
	nm = os.environ.get("NM")
	if not nm:
		nm = os.path.join(DEFAULT_PREFIX, "bin", "powerpc-be-beos-nm")
	database = {}
	for path in libs:
		if not os.path.exists(path):
			print("warning: no library %s" % path, file=sys.stderr)
			continue
		output = subprocess.run([nm, path], capture_output=True, text=True)
		for line in output.stdout.splitlines():
			fields = line.split()
			if not fields:
				continue
			symbol = fields[-1]
			if symbol.startswith("."):
				symbol = symbol[1:]
			demangled = mw.demangle(symbol)
			if demangled is None:
				continue
			key = normalize(demangled)
			candidate = (symbol, os.path.basename(path))
			if candidate not in database.setdefault(key, []):
				database[key].append(candidate)
	return database


def build_database_from_manifest(path):
	with open(path, encoding="utf-8") as file:
		manifest = json.load(file)
	if manifest.get("format") != 1 or not isinstance(manifest.get("libraries"), dict):
		raise ValueError("unsupported native export manifest")
	database = {}
	for library, details in sorted(manifest["libraries"].items()):
		library_hash = details.get("sha256")
		if not library_hash:
			raise ValueError("export manifest is missing hash for %s" % library)
		for exported in details.get("exports", []):
			symbol = exported.get("name")
			if not symbol:
				continue
			demangled = mw.demangle(symbol)
			if demangled is None:
				continue
			key = normalize(demangled)
			provider = "%s:%s[class=%s;sha256=%s]" % (
				library, exported.get("member", ""), exported.get("class", "?"),
				library_hash)
			candidate = (symbol, provider)
			if candidate not in database.setdefault(key, []):
				database[key].append(candidate)
	return database


class Symbol:
	def __init__(self, offset, name, section, aux_count):
		self.offset = offset
		self.name = name
		self.section = section
		self.aux_count = aux_count


class Xcoff:
	def __init__(self, data):
		self.data = data
		if len(data) < 20:
			raise ValueError("not an XCOFF object")
		self.magic, self.nscns, self.timdat, self.symptr, self.nsyms, \
			self.opthdr, self.flags = struct.unpack_from(">HHIIIHH", data, 0)
		if self.magic != 0x01DF:
			raise ValueError("not a 32-bit big-endian XCOFF object "
				"(magic 0x%04x)" % self.magic)

	def string_table(self):
		start = self.symptr + self.nsyms * 18
		if start + 4 > len(self.data):
			raise ValueError("bad symbol table offset")
		size = struct.unpack_from(">I", self.data, start)[0]
		return start, self.data[start:start + size]

	def symbols(self):
		strtab_start, strtab = self.string_table()
		result = []
		index = 0
		while index < self.nsyms:
			offset = self.symptr + index * 18
			name_field = self.data[offset:offset + 8]
			zeroes = struct.unpack_from(">I", name_field, 0)[0]
			if zeroes == 0:
				name_offset = struct.unpack_from(">I", name_field, 4)[0]
				name = self._string(strtab, name_offset)
			else:
				name = name_field.split(b"\0", 1)[0].decode("latin1")
			section = struct.unpack_from(">h", self.data, offset + 12)[0]
			aux_count = self.data[offset + 17]
			result.append(Symbol(offset, name, section, aux_count))
			index += 1 + aux_count
		return result

	def _string(self, strtab, offset):
		if offset >= len(strtab):
			return ""
		end = strtab.find(b"\0", offset)
		if end < 0:
			end = len(strtab)
		return strtab[offset:end].decode("latin1", "replace")

	def rewrite(self, names):
		"""Append renamed strings, preserving old offsets in auxiliary records."""
		start, strtab = self.string_table()
		if len(strtab) < 4:
			raise ValueError("truncated XCOFF string table")
		size = struct.unpack_from(">I", strtab)[0]
		if size != len(strtab) or size < 4:
			raise ValueError("invalid XCOFF string table size")
		data = bytearray(self.data[:start])
		strings = bytearray(strtab)
		offsets = {}
		for symbol in self.symbols():
			if symbol.name not in names:
				continue
			name = names[symbol.name]
			if name not in offsets:
				offsets[name] = len(strings)
				strings.extend(name.encode("latin1") + b"\0")
			struct.pack_into(">II", data, symbol.offset, 0, offsets[name])
		struct.pack_into(">I", strings, 0, len(strings))
		return bytes(data + strings) + self.data[start + size:]


def main(argv):
	if len(argv) < 3:
		print(__doc__.strip(), file=sys.stderr)
		return 2
	input_path = argv[1]
	output_path = argv[2]
	libs = None
	report = False
	strict = False
	db_path = None
	i = 3
	while i < len(argv):
		if argv[i] == "--lib" and i + 1 < len(argv):
			if libs is None:
				libs = []
			libs.append(argv[i + 1])
			i += 2
		elif argv[i] == "--database" and i + 1 < len(argv):
			db_path = argv[i + 1]
			i += 2
		elif argv[i] == "--report":
			report = True
			i += 1
		elif argv[i] == "--strict":
			strict = True
			i += 1
		else:
			print("unknown option", argv[i], file=sys.stderr)
			return 2

	if db_path is not None:
		database = load_database(db_path)
	elif libs is not None:
		database = build_database(libs)
	else:
		path = signature_database_path()
		if os.path.exists(path):
			database = load_database(path)
		else:
			database = build_database(all_libraries())
	with open(input_path, "rb") as file:
		data = file.read()
	obj = Xcoff(data)
	symbols = obj.symbols()

	names = {}
	mapped = 0
	unmapped = []
	ambiguous = []
	multiple_providers = []
	for symbol in symbols:
		name = symbol.name
		dot = name.startswith(".")
		core = name[1:] if dot else name
		if not core.startswith("_Z"):
			continue
		demangled = demangle_itanium(core)
		if demangled is None:
			continue
		# Keep allocation in the GCC/newlib runtime, whose malloc already
		# delegates to the shared libroot heap.
		if demangled.startswith(("operator new(", "operator new[](",
		                          "operator delete(", "operator delete[](")):
			continue
		if symbol.section != 0:
			# Definitions keep their GCC name, except for the static
			# Instantiate function that instantiate_object() looks up
			# by Metrowerks name in loaded images.
			exported = instantiate_name(demangled)
			if exported is not None:
				names[symbol.name] = ("." if dot else "") + exported
				mapped += 1
				if report:
					print("%-40s -> %s" % (name, names[symbol.name]))
			continue
		mw_symbol = None
		matched_ambiguously = False
		for variant in signature_variants(demangled):
			candidates = database.get(variant, [])
			unique_symbols = sorted(set(symbol for symbol, _ in candidates))
			if len(unique_symbols) == 1:
				mw_symbol = unique_symbols[0]
				providers = sorted(set(provider for _, provider in candidates))
				if len(providers) > 1:
					multiple_providers.append((name, variant, mw_symbol, providers))
				break
			if len(unique_symbols) > 1:
				ambiguous.append((name, demangled, variant, candidates))
				matched_ambiguously = True
				break
		if matched_ambiguously:
			continue
		if mw_symbol is None:
			unmapped.append((name, demangled))
			continue
		newname = ("." if dot else "") + mw_symbol
		names[symbol.name] = newname
		mapped += 1
		if report:
			print("%-40s -> %s" % (name, newname))

	if unmapped:
		print("warning: %d C++ symbols had no MW match:" % len(unmapped),
			file=sys.stderr)
		for name, demangled in unmapped[:20]:
			print("  %s  (%s)" % (name, demangled), file=sys.stderr)
	if ambiguous:
		print("warning: %d C++ symbols have ambiguous MW matches:" % len(ambiguous),
			file=sys.stderr)
		for name, demangled, variant, candidates in ambiguous:
			print("  %s  (%s; key %s)" % (name, demangled, variant), file=sys.stderr)
			for symbol, provider in candidates:
				print("    %s from %s" % (symbol, provider), file=sys.stderr)
		if strict:
			return 1
	if report:
		for name, key, mw_symbol, providers in multiple_providers:
			print("provider candidates for %s (%s -> %s): %s" %
				(name, key, mw_symbol, ", ".join(providers)))

	output = obj.rewrite(names)
	with open(output_path, "wb") as file:
		file.write(output)
	print("rewrote %d symbols (%d unchanged C++ misses) -> %s"
		% (mapped, len(unmapped), output_path))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
