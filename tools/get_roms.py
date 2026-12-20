"""Fetches freely licensed NES and Sega homebrew for the tests into the deploy folder RetroCE/ROMs/ (not in git, not in the
release: RetroCE comes with no games - the player's own ROMs go to the cards' ROMs folders). Each file is checked
against its SHA-256 pinned here.

- 240pee.nes - 240p Test Suite (pinobatch/240p-test-mini v0.23, GPL-2): the picture, the pad and the sound tests
- thwaite.nes - Thwaite (pinobatch/thwaite-nes v0.04, GPL-3): a missile-command game (the d-pad and A)
- nova.nes - Nova the Squirrel (NovaSquirrel/NovaTheSquirrel v1.0.6a, GPL-3): a scrolling platformer (the speed),
  MMC1 with a battery (the saves)
- 240pSuite.bin - 240p Test Suite for Genesis (Artemio Urbina, v1.17 from SourceForge testsuite240p, GPL-2):
  the picture, the pad and the sound tests (taken out of the release's zip)
- minesweeper.bin - Minesweeper-MD (Nightwolf-47/Minesweeper-MD v1.1.1, MIT): a Mega Drive puzzle (the d-pad, A, B, C)
- paper-io.bin - Paper-io (TomAwezome/paper-io-genesis 1.0, GPL-3): a Mega Drive action game (the speed)
- dragon_blaster.sms - Dragon Blaster (haroldo-ok/dragon-blaster v1.1, MIT): a Master System shooter (the Z80 side)
  (taken out of the release's zip)

    python tools/get_roms.py
"""
import hashlib
import io
import os
import urllib.request
import zipfile

ROMS = [
    ('240pee.nes', 'https://github.com/pinobatch/240p-test-mini/releases/download/v0.23/240pee.nes',
     '04f01d7372f66ea2befe325b9bd655a9fcc395a31fa46d9466286bb8f9d2e62e'),
    ('thwaite.nes', 'https://github.com/pinobatch/thwaite-nes/releases/download/v0.04/thwaite.nes',
     'a2df24d9c9f72e56c2fdc4c703becc47a5700ad0158da8208247635ebeb3779c'),
    ('nova.nes', 'https://github.com/NovaSquirrel/NovaTheSquirrel/releases/download/v1.0.6a/nova.nes',
     'e4780e90b9d1587489bfb797d2ca395be21371ea9262fa9f87f99324ec6960ab'),
    ('240pSuite.bin', 'https://downloads.sourceforge.net/project/testsuite240p/OldFiles/'
     'Sega_Genesis-MegaDrive-SegaCD_MegaCD/240p-MD-Genesis-1.17.zip',
     '1bd10749a380a404e85c74f6723daf011c34c57905392cbac22004261cfd4bd2', '240pSuite-1.17.bin'),
    ('minesweeper.bin', 'https://github.com/Nightwolf-47/Minesweeper-MD/releases/download/v1.1.1/minesweeper-md-111.bin',
     '8bef8734a3cbeaa9aa8988082e0afedfe3d67d530dd3b362861ead8ed3c52cf6'),
    ('paper-io.bin', 'https://github.com/TomAwezome/paper-io-genesis/releases/download/1.0/paper-io.bin',
     '0b2e9d7045d3bf1f910c9a353e83bc6e7e1adf86fb52f28cbfd731cfb9173794'),
    ('dragon_blaster.sms', 'https://github.com/haroldo-ok/dragon-blaster/releases/download/v1.1/'
     'dragon_blaster.v0.2.0.sms.zip',
     '6b9c97301d60467d65312af0e639fb9e8265df5e9e8cacd8f7a544081ee9138e', 'dragon_blaster.v0.2.0.sms'),
]


def main():
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'RetroCE', 'ROMs')
    os.makedirs(out, exist_ok=True)
    for entry in ROMS:
        name, url, sha = entry[:3]
        req = urllib.request.Request(url, headers={'User-Agent': 'curl/8'})   # (SourceForge: a page, not the file)
        data = urllib.request.urlopen(req).read()
        got = hashlib.sha256(data).hexdigest()
        if got != sha:
            raise SystemExit('%s: SHA-256 %s, wanted %s' % (name, got, sha))
        if len(entry) > 3:   # the ROM inside a release's zip (the zip's SHA-256 pinned)
            data = zipfile.ZipFile(io.BytesIO(data)).read(entry[3])
        path = os.path.join(out, name)
        with open(path, 'wb') as f:
            f.write(data)
        print(path)


if __name__ == '__main__':
    main()
