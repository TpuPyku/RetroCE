"""Fetches freely licensed NES homebrew for the tests into the deploy folder RetroCE/ROMs/ (not in git, not in the
release: RetroCE comes with no games - the player's own ROMs go to the cards' ROMs folders). Each file is checked
against its SHA-256 pinned here.

- 240pee.nes - 240p Test Suite (pinobatch/240p-test-mini v0.23, GPL-2): the picture, the pad and the sound tests
- thwaite.nes - Thwaite (pinobatch/thwaite-nes v0.04, GPL-3): a missile-command game (the d-pad and A)
- nova.nes - Nova the Squirrel (NovaSquirrel/NovaTheSquirrel v1.0.6a, GPL-3): a scrolling platformer (the speed),
  MMC1 with a battery (the saves)

    python tools/get_roms.py
"""
import hashlib
import os
import urllib.request

ROMS = [
    ('240pee.nes', 'https://github.com/pinobatch/240p-test-mini/releases/download/v0.23/240pee.nes',
     '04f01d7372f66ea2befe325b9bd655a9fcc395a31fa46d9466286bb8f9d2e62e'),
    ('thwaite.nes', 'https://github.com/pinobatch/thwaite-nes/releases/download/v0.04/thwaite.nes',
     'a2df24d9c9f72e56c2fdc4c703becc47a5700ad0158da8208247635ebeb3779c'),
    ('nova.nes', 'https://github.com/NovaSquirrel/NovaTheSquirrel/releases/download/v1.0.6a/nova.nes',
     'e4780e90b9d1587489bfb797d2ca395be21371ea9262fa9f87f99324ec6960ab'),
]


def main():
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'RetroCE', 'ROMs')
    os.makedirs(out, exist_ok=True)
    for name, url, sha in ROMS:
        data = urllib.request.urlopen(url).read()
        got = hashlib.sha256(data).hexdigest()
        if got != sha:
            raise SystemExit('%s: SHA-256 %s, wanted %s' % (name, got, sha))
        path = os.path.join(out, name)
        with open(path, 'wb') as f:
            f.write(data)
        print(path)


if __name__ == '__main__':
    main()
