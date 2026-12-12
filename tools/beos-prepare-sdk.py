#!/usr/bin/env python3
"""Copy BeOS kit headers into a separate GCC compatibility SDK.

Usage: beos-prepare-sdk.py EXTRACTED_HEADERS DESTINATION
The source must contain be/ and posix/endian.h. Newlib supplies POSIX headers.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import os
import subprocess
import sys


def prepare(source, destination):
    if not (source / 'be/BeBuild.h').is_file():
        raise ValueError('Expected extracted headers/be/BeBuild.h')
    if source.resolve() == destination.resolve() or source.resolve() in destination.resolve().parents:
        raise ValueError('Destination must be separate from the source SDK')
    if destination.exists():
        raise ValueError('Destination already exists')
    shutil.copytree(source / 'be', destination / 'include')
    include = destination / 'include'
    # Preserve newlib's numeric byte-order constants and supply the
    # double-underscore names expected by Be's ByteOrder.h.
    (include / 'endian.h').write_text(
        '#ifndef RETRO68_BEOS_ENDIAN_H\n#define RETRO68_BEOS_ENDIAN_H\n'
        '#include <machine/endian.h>\n'
        '#define __BYTE_ORDER _BYTE_ORDER\n'
        '#define __BIG_ENDIAN _BIG_ENDIAN\n'
        '#define __LITTLE_ENDIAN _LITTLE_ENDIAN\n'
        '#endif\n')
    build = include / 'BeBuild.h'
    text = build.read_text()
    start = text.index('/* cpp kit */')
    end = text.index('/* support kit */', start)
    text = text[:start] + '#ifndef __GNUC__\n' + text[start:end] + '#endif\n\n' + text[end:]
    # GNU C++ uses the existing newlib/GNU runtime, not Metrowerks exports.
    text = text.replace('__declspec(dllexport)', '').replace('__declspec(dllimport)', '')
    build.write_text(text)
    window = include / 'interface/Window.h'
    text = window.read_text()
    marker = 'class BWindow : public BLooper {'
    if marker not in text:
        raise ValueError('Unrecognized Window.h')
    window.write_text(text.replace(marker, 'class _CEventPort_;\n\n' + marker, 1))
    manifest = {str(path.relative_to(source)): hashlib.sha256(path.read_bytes()).hexdigest()
                for path in sorted((source / 'be').rglob('*')) if path.is_file()}
    manifest['posix/endian.h'] = hashlib.sha256((source / 'posix/endian.h').read_bytes()).hexdigest()
    (destination / 'source-sha256.json').write_text(json.dumps(manifest, indent=2) + '\n')
    paths = [include] + sorted(path for path in include.iterdir() if path.is_dir())
    (destination / 'includes.json').write_text(json.dumps([str(path.resolve()) for path in paths], indent=2)+'\n')
    print('Prepared SDK', destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('headers', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--toolchain', type=Path,
                        help='Also generate libbe imports and the signature database')
    parser.add_argument('--make-import', type=Path)
    parser.add_argument('--libraries', type=Path)
    args = parser.parse_args()
    prepare(args.headers, args.destination)
    if args.toolchain:
        toolchain = args.toolchain.resolve()
        libraries = args.libraries or args.headers.parent / 'lib'
        importer = args.make_import or toolchain / 'bin/MakeImport'
        libdir = args.destination / 'lib'
        libdir.mkdir()
        env = dict(os.environ, MAKEIMPORT_TOOL_PREFIX=str(toolchain / 'bin/powerpc-be-beos-'))
        inputs = {}
        for source, output in (('libbe.so', 'libbe.a'), ('libroot.so', 'libroot-native.a')):
            path = libraries / source
            inputs[source] = hashlib.sha256(path.read_bytes()).hexdigest()
            subprocess.run([str(importer), str(path), str(libdir / output), '--no-cfrg'],
                           env=env, check=True)
        env['NM'] = str(toolchain / 'bin/powerpc-be-beos-nm')
        subprocess.run([sys.executable, str(Path(__file__).with_name('gen-mw-symbols.py')),
                        str(args.destination / 'mw-symbols.txt'),
                        '--lib', str(libdir / 'libbe.a'),
                        '--lib', str(libdir / 'libroot-native.a')], env=env, check=True)
        (args.destination / 'libraries-sha256.json').write_text(json.dumps(inputs, indent=2)+'\n')


if __name__ == '__main__':
    main()
