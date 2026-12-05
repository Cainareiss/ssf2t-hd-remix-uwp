#!/usr/bin/env python3
"""Stage the pinned runtime + desktop fixes + UWP patches without altering the checkout."""
import argparse
import os
import shutil
from pathlib import Path
import subprocess
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parent.parent

def prepare(source: Path, output: Path):
    baseline = dict(line.split('=', 1) for line in
                    (ROOT / 'patches/rexglue-sdk/baseline.env').read_text().splitlines()
                    if '=' in line and not line.startswith('#'))
    revision = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
    if revision != baseline['SDK_COMMIT']:
        raise RuntimeError('ReXGlue checkout does not match the pinned SDK commit')
    if output.exists():
        raise RuntimeError('Use a new output directory; existing builds are never overwritten')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        stage = Path(temp) / 'source'
        stage.mkdir()
        archive = Path(temp) / 'source.tar'
        subprocess.run(['git', '-C', str(source), 'archive', '--format=tar',
                        '--output', str(archive.resolve()), 'HEAD'], check=True)
        with tarfile.open(archive) as package:
            package.extractall(stage, filter='data')
        patches = sorted(p for p in (ROOT / 'patches/rexglue-sdk').glob('*.patch')
                         if not p.name.endswith('.linux.patch'))
        patches += sorted((ROOT / 'uwp/patches').glob('*.patch'))
        # Exported source has no .git; --unsafe-paths is deliberately not used.
        environment = dict(os.environ, GIT_CEILING_DIRECTORIES=str(stage.parent))
        for patch in patches:
            # Windows checkouts may convert new patch files to CRLF, while
            # git archive exports the source with its committed LF endings.
            patch_data = patch.read_bytes().replace(b'\r\n', b'\n')
            subprocess.run(['git', 'apply', '--check', '-'], input=patch_data,
                           cwd=stage, env=environment, check=True)
            subprocess.run(['git', 'apply', '-'], input=patch_data,
                           cwd=stage, env=environment, check=True)
        for overlay in (ROOT / 'uwp/runtime').glob('*'):
            if overlay.is_file():
                shutil.copyfile(overlay, stage / 'src/ui' / overlay.name)
        (stage / 'ssf2t-uwp-source.txt').write_text(
            revision + '\n' + '\n'.join(str(p.relative_to(ROOT)) for p in patches) + '\n')
        stage.rename(output)
    print(f'Prepared {len(patches)} patches in {output}')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    prepare(args.source.resolve(), args.output.resolve())
