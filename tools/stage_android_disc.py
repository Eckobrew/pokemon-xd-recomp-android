#!/usr/bin/env python3
"""Stage a local XD RVZ from a file or ZIP for a personal Android build."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('source', type=Path)
args = parser.parse_args()
assets = Path(__file__).resolve().parents[1] / 'android/app/src/main/assets'
assets.mkdir(parents=True, exist_ok=True)
target = assets / 'game.rvz'
part = assets / 'game.rvz.partial'
try:
    if zipfile.is_zipfile(args.source):
        with zipfile.ZipFile(args.source) as archive:
            names = [n for n in archive.namelist() if n.lower().endswith('.rvz')]
            if len(names) != 1:
                raise SystemExit('Expected exactly one RVZ disc in the ZIP.')
            with archive.open(names[0]) as src, part.open('wb') as dst:
                shutil.copyfileobj(src, dst, 1024 * 1024)
    else:
        if args.source.suffix.lower() != '.rvz':
            raise SystemExit('Supply an RVZ file or ZIP containing one.')
        with args.source.open('rb') as src, part.open('wb') as dst:
            shutil.copyfileobj(src, dst, 1024 * 1024)
    with part.open('rb') as src:
        if src.read(4) != b'RVZ\x01':
            raise SystemExit('The supplied file is not an RVZ disc.')
        src.seek(0)
        digest = hashlib.file_digest(src, 'sha256').hexdigest()
    size = part.stat().st_size
    part.replace(target)
    (assets / 'game.json').write_text(json.dumps({'size': size, 'sha256': digest}))
    print(f'Staged XD disc ({size} bytes, SHA-256 {digest})')
finally:
    part.unlink(missing_ok=True)
