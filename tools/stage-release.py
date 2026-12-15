#!/usr/bin/env python3
"""Normalize a successful CI run's artifacts into one release candidate."""
import argparse
import gzip
import hashlib
from pathlib import Path
import re
import shutil
import tarfile
import tempfile
import zipfile


# artifact directory, uploaded filename, release filename, payload type
ASSETS = (
    ('cloudline-singularity-linux-x64', 'cloudline-linux-x64.tar', 'cloudline-linux-x64.tar.gz', 'linux-game'),
    ('cloudline-singularity-windows-x64', 'cloudline-windows-x64.tar', 'cloudline-windows-x64.tar.gz', 'windows-game'),
    ('cloudline-android-debug', 'cloudline.apk', 'cloudline-android-debug.apk', 'apk'),
    ('singularity-standalone-ubuntu-latest', 'singularity-sdk.tar.gz', 'singularity-sdk-linux-x64.tar.gz', 'linux-sdk'),
    ('singularity-standalone-windows-latest', 'singularity-sdk.tar.gz', 'singularity-sdk-windows-x64.tar.gz', 'windows-sdk'),
    ('singularity-standalone-macos-latest', 'singularity-sdk.tar.gz', 'singularity-sdk-macos.tar.gz', 'macos-sdk'),
    ('singularity-standalone-c-os-x86_64', 'singularity-sdk-c-os-x86_64.tar.gz', 'singularity-sdk-c-os-x86_64.tar.gz', 'c-os-sdk'),
    ('singularity-standalone-linux-i686', 'singularity-sdk-linux-i686.tar.gz', 'singularity-sdk-linux-i686.tar.gz', 'linux-i686-sdk'),
    ('singularity-android-aot-debug', 'singularity-aot.apk', 'singularity-android-aot-debug.apk', 'apk'),
    ('ran-vscode-extension-vsix', 'ran-lang.vsix', 'ran-lang.vsix', 'vsix'),
)


def check_tar(path, kind):
    windows = kind.startswith('windows-')
    game = kind.endswith('-game')
    sdk = 'cloudline-release/sdk' if game else 'singularity-sdk'
    seed = f'{sdk}/lib/singularity/ran-bootstrap' + ('.exe' if windows else '')
    modules = ('arena', 'base64', 'canvas', 'cli', 'clock', 'color', 'csv', 'date', 'duration', 'file', 'ini', 'map', 'mat4', 'path', 'pcall', 'quat', 'text', 'text_map', 'vec2', 'vec3')
    required = [f'{sdk}/bin/singularity', seed, f'{sdk}/share/singularity/RAN_VERSION',
                f'{sdk}/share/singularity/singularity-manifest.py', f'{sdk}/share/singularity/singularity_fetch.py']
    required += [f'{sdk}/share/singularity/std/{module}.rnc' for module in modules]
    for addon in ('rnua', 'rnython', 'raylib'):
        required += [f'{sdk}/share/singularity/std/{addon}.rnc',
                     f'{sdk}/share/singularity/addons/{addon}.c']
    if game:
        base = 'cloudline-release/game'
        binary = f'{base}/cloudline' + ('.exe' if windows else '')
        required += [binary, f'{base}/vault.wav', f'{base}/escape.wav']
        if not 2_000_000 <= path.stat().st_size <= 8_000_000:
            raise ValueError(f'{path.name}: unpacked game bundle is outside the 2–8 MB gate')
    if kind == 'c-os-sdk':
        required.append('ran-c-os-demo')
    with tarfile.open(path, 'r:*') as archive:
        members = {m.name: m for m in archive}
        for name in required:
            member = members.get(name)
            if not member or not member.isfile() or not member.size:
                raise ValueError(f'{path}: missing or empty {name}')
        if not windows:
            executables = [seed, f'{sdk}/bin/singularity']
            if game:
                executables.append(binary)
            if kind == 'c-os-sdk':
                executables.append('ran-c-os-demo')
            if any(not members[name].mode & 0o111 for name in executables):
                raise ValueError(f'{path}: a Unix executable lost its mode')


def check_zip(path, kind):
    required = ('AndroidManifest.xml', 'classes.dex') if kind == 'apk' else ('extension/package.json',)
    with zipfile.ZipFile(path) as archive:
        for name in required:
            if not archive.getinfo(name).file_size:
                raise ValueError(f'{path}: empty {name}')
        bad = archive.testzip()
        if bad:
            raise ValueError(f'{path}: invalid ZIP member {bad}')


def stage(inputs, output, commit):
    if not re.fullmatch(r'[0-9a-f]{40}', commit):
        raise ValueError('expected the full tested Git commit SHA')
    if output.exists() or output.is_symlink():
        raise ValueError(f'destination already exists: {output}')
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='.release-') as temporary:
        payload = Path(temporary) / 'payload'
        payload.mkdir()
        for folder, source_name, dest_name, kind in ASSETS:
            source = inputs / folder / source_name
            if not source.is_file():
                raise ValueError(f'missing CI artifact: {source}')
            dest = payload / dest_name
            if kind in ('apk', 'vsix'):
                check_zip(source, kind)
                if dest_name == 'cloudline-android-debug.apk' and not 2_000_000 <= source.stat().st_size <= 8_000_000:
                    raise ValueError(f'{source}: Cloudline APK is outside the 2–8 MB gate')
                shutil.copyfile(source, dest)
            else:
                check_tar(source, kind)
                if source.suffix == '.tar':
                    with source.open('rb') as raw, dest.open('wb') as out:
                        with gzip.GzipFile(filename='', fileobj=out, mode='wb', mtime=0) as compressed:
                            shutil.copyfileobj(raw, compressed)
                else:
                    shutil.copyfile(source, dest)
        example = Path(__file__).resolve().parents[1] / 'examples' / 'step_undo.rn'
        if not example.is_file():
            raise ValueError(f'missing Ran step demo source: {example}')
        shutil.copyfile(example, payload / 'step-undo-example.rn')
        (payload / 'COMMIT.txt').write_text(commit + '\n', encoding='ascii')
        checksums = [f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}'
                     for p in sorted(payload.iterdir())]
        (payload / 'SHA256SUMS').write_text('\n'.join(checksums) + '\n', encoding='ascii')
        payload.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('artifacts', type=Path, help='directory from download-artifact (separate folders)')
    parser.add_argument('destination', type=Path, help='new release directory')
    parser.add_argument('--commit', required=True, help='full tested Git commit SHA')
    args = parser.parse_args()
    try:
        stage(args.artifacts, args.destination, args.commit)
    except (OSError, KeyError, ValueError, EOFError, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.exit(1, f'release staging: {error}\n')
    print(args.destination)


if __name__ == '__main__':
    main()
