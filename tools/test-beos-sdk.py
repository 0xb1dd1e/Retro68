#!/usr/bin/env python3
"""Build direct SDK regression PEFs; optionally run them on a live BeBox.

The hardware mode uses the existing bebox session and transfer tools. It never
starts an emulator or requests/stores credentials. All output goes in --output.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, required=True)
    parser.add_argument('--toolchain', type=Path, required=True)
    parser.add_argument('--compiler', type=Path)
    parser.add_argument('--compiler-prefix', type=Path)
    parser.add_argument('--runtime-dir', type=Path)
    parser.add_argument('--make-pef', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--hardware-tools', type=Path,
                        help='BeBox project tools directory; run built PEFs on hardware')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    args.output.mkdir(parents=True, exist_ok=True)
    common = [sys.executable, str(root / 'tools/beos-cxx.py')]
    for option in ('sdk', 'toolchain', 'compiler', 'compiler_prefix',
                   'runtime_dir', 'make_pef'):
        value = getattr(args, option)
        if value is not None:
            common.extend(['--' + option.replace('_', '-'), str(value)])
    cases = [
        ('beos-mw-import-native', 'mw_native_imports.cpp', [], 'found=7'),
        ('beos-mw-rtti-secondary', 'mw_native_secondary_rtti.cpp', [],
         'sibling=1 void=1'),
        ('beos-mw-gui-callbacks', 'mw_gui_callbacks.cpp', [],
         'mouse=1 keys=1 point=12,34 key=y'),
        ('beos-mw-import-sdk', 'mw_sdk_imports.cpp', ['-lmedia', '-lnet'],
         'bitmap=1 readv=1 network=1 data=1 roster=1 status=0'),
        ('beos-mw-import-sdk-socket-first', 'mw_sdk_imports.cpp',
         ['-DSOCKET_FIRST', '-lmedia', '-lnet'],
         'bitmap=1 readv=1 network=1 data=1 roster=1 status=0'),
    ]
    results = []
    try:
        # Complete every build before uploading or launching anything.
        for name, source, flags, expected in cases:
            pef = args.output / (name + '.pef')
            result = subprocess.run(common + ['--compare-rewrite', '--',
                                    str(root / 'BeBoxTests/src' / source)]
                                    + flags + ['-o', str(pef)],
                                    capture_output=True, text=True)
            (args.output / (name + '.build.log')).write_text(result.stdout + result.stderr)
            result.check_returncode()
            # GCC RTTI/runtime references correctly have no MW match; the
            # successful final link resolves those from GCC runtime archives.
            if 'rewrote 0 symbols (' not in result.stdout + result.stderr:
                raise RuntimeError('%s still needs import rewriting' % name)
            results.append({'name': name, 'built': True, 'hardware_passed': False})
        if args.hardware_tools:
            session = [sys.executable, str(args.hardware_tools / 'bebox_session.py'), 'run']
            subprocess.run(session + ['--timeout', '20',
                                     'mkdir -p /boot/home/retro68-tests'], check=True)
            subprocess.run([sys.executable, str(args.hardware_tools / 'bebox_xfer.py'),
                            'cp'] + [str(args.output / (name + '.pef'))
                                     for name, _, _, _ in cases]
                           + ['bebox:/boot/home/retro68-tests/'], check=True)
            for record, (name, _, _, expected) in zip(results, cases):
                result = subprocess.run(session + ['--timeout', '45',
                    'cd /boot/home/retro68-tests && ./%s.pef' % name],
                    capture_output=True, text=True)
                (args.output / (name + '.hardware.log')).write_text(
                    result.stdout + result.stderr)
                result.check_returncode()
                if expected not in result.stdout:
                    raise RuntimeError('%s did not report expected runtime results' % name)
                record['hardware_passed'] = True
                print(result.stdout.strip(), flush=True)
    finally:
        (args.output / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
    print('passed %d direct SDK builds%s' %
          (len(results), ' and BeBox runs' if args.hardware_tools else ''))


if __name__ == '__main__':
    main()
