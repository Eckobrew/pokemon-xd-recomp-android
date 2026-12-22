#!/usr/bin/env python3
"""Verify the disc payload and removal of direct-touch hooks in a personal APK."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('apk', type=Path)
parser.add_argument('--report', type=Path)
args = parser.parse_args()
with zipfile.ZipFile(args.apk) as apk:
    metadata = json.loads(apk.read('assets/game.json'))
    entry = apk.getinfo('assets/game.rvz')
    if entry.file_size != metadata['size'] or entry.compress_type != zipfile.ZIP_STORED:
        raise SystemExit('The RVZ payload has an unexpected size or ZIP compression.')
    with apk.open(entry) as data:
        digest = hashlib.file_digest(data, 'sha256').hexdigest()
    if digest != metadata['sha256']:
        raise SystemExit('The bundled disc does not match its metadata.')
    native = apk.read('lib/arm64-v8a/libxdgame.so')
    for hook in [b'PortXD_TouchGameInit', b'PortXD_TouchPollSettingsEvent', b'PortXD_TouchApplyWindowKeys', b'PortTouchPad_SetGameCallbacks']:
        if hook in native:
            raise SystemExit('Direct-touch hook remains in the native library: ' + hook.decode())
    report = {'apk': str(args.apk), 'apkSizeBytes': args.apk.stat().st_size,
              'discSizeBytes': entry.file_size, 'discSHA256': digest,
              'directTouchHooksAbsent': True}
    print(json.dumps(report, indent=2))
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + '\n')
