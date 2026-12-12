"""Builds the release zip from build/ (run build.bat first): dist/HF-Blade-<version>.zip.

The zip holds the files that go next to METAL GEAR RISING REVENGEANCE.exe, plus a plain-text quick start
(docs/QUICKSTART.txt) and the license. The version is read from src/version.h.

Usage: py -3 tools/make_release.py
"""
import os
import re
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    vh = open(os.path.join(ROOT, 'src', 'version.h'), encoding='utf-8').read()
    version = '.'.join(re.search(r'HFB_VERSION_%s\s+(\d+)' % k, vh).group(1) for k in ('MAJOR', 'MINOR', 'PATCH'))
    files = [
        ('build/dinput8.dll', 'dinput8.dll'),
        ('build/hfblade-launcher.exe', 'hfblade-launcher.exe'),
        ('src/launcher/banner.jpg', 'hfblade-banner.jpg'),
        ('hfblade.ini', 'hfblade.ini'),
        ('docs/QUICKSTART.txt', 'HF Blade - Read me.txt'),   # plain text: opens in Notepad, works offline
        ('LICENSE', 'LICENSE.txt'),
    ]
    missing = [src for src, _ in files if not os.path.isfile(os.path.join(ROOT, src))]
    if missing:
        sys.exit('missing: ' + ', '.join(missing) + ' (run build.bat first)')
    exe = open(os.path.join(ROOT, 'build/hfblade-launcher.exe'), 'rb').read()
    for k in (1, 2):   # the cut sounds are git-ignored: do not release a build made without them
        mp3 = os.path.join(ROOT, 'hfblade-sounds', f'steel-blade-slice-{k}.mp3')
        if not os.path.isfile(mp3) or open(mp3, 'rb').read() not in exe:
            sys.exit(f'the launcher was built without {os.path.basename(mp3)} (put it in hfblade-sounds/ and run build.bat)')
    os.makedirs(os.path.join(ROOT, 'dist'), exist_ok=True)
    out = os.path.join(ROOT, 'dist', f'HF-Blade-{version}.zip')
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for src, name in files:
            z.write(os.path.join(ROOT, src), name)
    print(f'{out} ({os.path.getsize(out) // 1024} KB)')


if __name__ == '__main__':
    main()
