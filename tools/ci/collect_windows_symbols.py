#!/usr/bin/env python3
"""Collect the debug symbols of the Windows binaries that ship, for crash reports.

A crash record names a location as ``module+0xOFFSET``. Only the PDB written when
that exact module was linked turns the offset into a function and a source line,
so the symbols are kept beside the package as a separate workflow artifact. They
are never copied into the player package.
"""
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path

REQUIRED = ('new-horizons.exe', 'VCMI_lib.dll')


def sha256(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def codeview(binary):
    """Return (identity, PDB path) from the module's CodeView record, or None.

    The linker writes "RSDS", a 16-byte GUID, a 4-byte age and the path of the PDB
    it produced into every module linked with debug information. A debugger
    accepts a PDB only when GUID and age match, so this names the exact file.
    """
    data = Path(binary).read_bytes()
    at = data.find(b'RSDS')
    while at != -1:
        end = data.find(b'\0', at + 24, at + 24 + 1024)
        if end != -1:
            try:
                path = data[at + 24:end].decode('utf-8')
            except UnicodeDecodeError:
                path = ''
            if path.lower().endswith('.pdb'):
                age = int.from_bytes(data[at + 20:at + 24], 'little')
                return data[at + 4:at + 20].hex().upper() + format(age, 'X'), path
        at = data.find(b'RSDS', at + 4)
    return None


def files_below(root, pattern='*'):
    """Paths below root in one order everywhere: Windows sorts Path objects without regard to case."""
    return sorted(Path(root).rglob(pattern), key=lambda path: path.relative_to(root).as_posix())


def find_symbols(build_root, excluded):
    """Map a lower-case module stem to its PDB under the build tree."""
    found = {}
    for pdb in files_below(build_root, '*.pdb'):
        if any(parent in pdb.parents for parent in excluded) or pdb.is_symlink() or not pdb.is_file():
            continue
        # The linker's PDB sits beside its module; a compiler's vc*.pdb does not carry the name.
        found.setdefault(pdb.stem.lower(), pdb)
    return found


def collect(build_root, install_dir, output_dir, source_revision):
    build_root, install_dir, output_dir = (Path(value).resolve() for value in (build_root, install_dir, output_dir))
    if output_dir.exists() and any(output_dir.iterdir()):
        raise RuntimeError('Symbol output directory must be new or empty')
    output_dir.mkdir(parents=True, exist_ok=True)
    by_name = find_symbols(build_root, (install_dir, output_dir))
    linked, without = [], []
    for binary in files_below(install_dir):
        if binary.suffix.lower() not in ('.exe', '.dll') or binary.is_symlink() or not binary.is_file():
            continue
        module = binary.relative_to(install_dir)
        record = codeview(binary)
        # Prefer the file the module itself names: two targets may share a file name.
        pdb = Path(record[1]) if record else None
        if pdb is None or not pdb.is_file() or build_root not in pdb.resolve().parents:
            pdb = by_name.get(binary.stem.lower()) if record or module.as_posix() in REQUIRED else None
        if pdb is None:
            without.append(module.as_posix())
            continue
        linked.append((binary, module, record, pdb))
    names = [pdb.name.lower() for _, _, _, pdb in linked]
    modules = []
    for binary, module, record, pdb in linked:
        # The portable entry point links a new-horizons.pdb like the client's. The
        # module at the top keeps the linker's name; the other adds its folder.
        shared = names.count(pdb.name.lower()) > 1
        target = output_dir / ('-'.join((*module.parent.parts, pdb.name)) if shared else pdb.name)
        if target.exists():
            raise RuntimeError('Two shipped modules share the symbol file name ' + target.name)
        shutil.copyfile(pdb, target)
        modules.append({
            'module': module.as_posix(),
            'moduleSha256': sha256(binary),
            'moduleBytes': binary.stat().st_size,
            'symbols': target.name,
            'linkedAs': pdb.name,
            'symbolsSha256': sha256(target),
            'symbolIdentity': record[0] if record else None,
        })
    missing = [name for name in REQUIRED if name not in {entry['module'] for entry in modules}]
    if missing:
        raise RuntimeError('No debug symbols were linked for: ' + ', '.join(missing))
    manifest = {
        'format': 1,
        'sourceRevision': source_revision,
        'use': 'Resolve module+0xOFFSET from a crash report; see docs/developers/Bug_Reporting.md.',
        'modules': modules,
        'modulesWithoutSymbols': without,
    }
    (output_dir / 'SYMBOLS.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    return manifest


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-root', required=True, help='Configured Windows build directory holding the linked PDBs')
    parser.add_argument('--install-dir', required=True, help='Installed tree whose executables and DLLs ship')
    parser.add_argument('--output-dir', required=True, help='New directory for the symbol artifact')
    parser.add_argument('--source-revision', required=True, help='Commit the binaries were built from')
    args = parser.parse_args(argv)
    try:
        manifest = collect(args.build_root, args.install_dir, args.output_dir, args.source_revision)
    except (OSError, RuntimeError) as error:
        print(f'Could not collect debug symbols: {error}', file=sys.stderr)
        return 1
    print(f"Collected symbols for {len(manifest['modules'])} modules; {len(manifest['modulesWithoutSymbols'])} have none.")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
