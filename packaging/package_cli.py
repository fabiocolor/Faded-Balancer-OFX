#!/usr/bin/env python3
"""Package the built faded-balancer command line for one platform.

    python packaging/package_cli.py 1.11.0 --executable build/faded-balancer --output dist

Writes FadedBalancerCLI-<version>-<platform>.tar.gz (.zip on Windows) with the
command, its guide, the licences and a manifest (commit, SHA-256, GPU backends),
after checking that the command starts and reports this version. Uncommitted
source is refused. Existing files are never overwritten. Standard library only.
"""
import argparse
import hashlib
import json
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORMS = {('Windows', 'amd64'): 'windows-x64', ('Linux', 'x86_64'): 'linux-x64', ('Darwin', 'arm64'): 'macos-universal',
             ('Darwin', 'x86_64'): 'macos-universal'}


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('version')
    a.add_argument('--executable', type=Path, required=True)
    a.add_argument('--output', type=Path, required=True)
    args = a.parse_args()
    target = PLATFORMS.get((platform.system(), platform.machine().lower()))
    if not target:
        sys.exit(f'unsupported platform {platform.system()} {platform.machine()}')
    declared = re.search(r'kCliVersion = "([^"]+)"', (ROOT / 'src/FadedBalancerCLI.cpp').read_text(encoding='utf-8'))[1]
    if declared != args.version:
        sys.exit(f'src/FadedBalancerCLI.cpp declares {declared}, not {args.version}')
    git = lambda *c: subprocess.check_output(['git', '-C', str(ROOT), *c], text=True).strip()
    if git('status', '--porcelain', '--untracked-files=no'):
        sys.exit('uncommitted changes; a release packages only committed source')
    said = subprocess.check_output([str(args.executable.resolve()), 'version'], text=True)
    if f' {args.version} ' not in said:
        sys.exit(f'the command reports "{said.strip()}", not {args.version}')
    controls = json.loads(subprocess.check_output([str(args.executable.resolve()), 'controls'], text=True))
    if sys.platform == 'darwin':
        archs = subprocess.check_output(['lipo', '-archs', str(args.executable)], text=True).split()
        if set(archs) != {'arm64', 'x86_64'}:
            sys.exit(f'not a universal binary: {archs}')

    windows = target.startswith('windows')
    stem = f'FadedBalancerCLI-{args.version}-{target}'
    destination = args.output.resolve() / (stem + ('.zip' if windows else '.tar.gz'))
    if destination.exists():
        sys.exit(f'{destination} exists; releases are never overwritten')
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='fb-cli-') as tmp:
        folder = Path(tmp) / stem
        folder.mkdir()
        command = folder / ('faded-balancer.exe' if windows else 'faded-balancer')
        shutil.copy2(args.executable, command)
        command.chmod(0o755)
        shutil.copy2(ROOT / 'docs/CLI.md', folder / 'README.md')
        shutil.copy2(ROOT / 'LICENSE', folder / 'LICENSE')
        shutil.copytree(ROOT / 'packaging/notices', folder / 'notices')
        manifest = {'product': 'Faded Balancer Pro command line', 'version': args.version, 'platform': target,
                    'source_commit': git('rev-parse', 'HEAD'), 'executable_sha256': sha256(command),
                    'supported_backends': controls['backends']['supported']}
        (folder / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        made = shutil.make_archive(str(Path(tmp) / 'out'), 'zip' if windows else 'gztar', tmp, stem)
        with destination.open('xb') as out, open(made, 'rb') as src:
            shutil.copyfileobj(src, out)
    print(f'{sha256(destination)}  {destination.name}')


if __name__ == '__main__':
    main()
