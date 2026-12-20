"""Fetches freely licensed NES and Sega homebrew for the tests into the deploy folder RetroCE/ROMs/ (not in git, not in the
release: RetroCE comes with no games - the player's own ROMs go to the cards' ROMs folders). Each file is checked
against its SHA-256 pinned here.

- NES/240pee.nes - 240p Test Suite (pinobatch/240p-test-mini v0.23, GPL-2): the picture, the pad and the sound tests
- NES/thwaite.nes - Thwaite (pinobatch/thwaite-nes v0.04, GPL-3): a missile-command game (the d-pad and A)
- NES/nova.nes - Nova the Squirrel (NovaSquirrel/NovaTheSquirrel v1.0.6a, GPL-3): a scrolling platformer (the speed),
  MMC1 with a battery (the saves)
- SEGA/240pSuite.bin - 240p Test Suite for Genesis (Artemio Urbina, v1.17 from SourceForge testsuite240p, GPL-2):
  the picture, the pad and the sound tests (taken out of the release's zip)
- SEGA/minesweeper.bin - Minesweeper-MD (Nightwolf-47/Minesweeper-MD v1.1.1, MIT): a Mega Drive puzzle (the d-pad, A, B, C)
- SEGA/paper-io.bin - Paper-io (TomAwezome/paper-io-genesis 1.0, GPL-3): a Mega Drive action game (the speed)
- SEGA/dragon_blaster.sms - Dragon Blaster (haroldo-ok/dragon-blaster v1.1, MIT): a Master System shooter (the Z80 side)
  (taken out of the release's zip)

    python tools/get_roms.py
"""
import hashlib
import io
import os
import urllib.request
import zipfile

# (name, folder, url, the download's SHA-256[, the ROM in its zip]), then README.txt's line: title, author, licence, source
ROMS = [
    ('240pee.nes', 'NES', 'https://github.com/pinobatch/240p-test-mini/releases/download/v0.23/240pee.nes',
     '04f01d7372f66ea2befe325b9bd655a9fcc395a31fa46d9466286bb8f9d2e62e'),
    ('thwaite.nes', 'NES', 'https://github.com/pinobatch/thwaite-nes/releases/download/v0.04/thwaite.nes',
     'a2df24d9c9f72e56c2fdc4c703becc47a5700ad0158da8208247635ebeb3779c'),
    ('nova.nes', 'NES', 'https://github.com/NovaSquirrel/NovaTheSquirrel/releases/download/v1.0.6a/nova.nes',
     'e4780e90b9d1587489bfb797d2ca395be21371ea9262fa9f87f99324ec6960ab'),
    ('240pSuite.bin', 'SEGA', 'https://downloads.sourceforge.net/project/testsuite240p/OldFiles/'
     'Sega_Genesis-MegaDrive-SegaCD_MegaCD/240p-MD-Genesis-1.17.zip',
     '1bd10749a380a404e85c74f6723daf011c34c57905392cbac22004261cfd4bd2', '240pSuite-1.17.bin'),
    ('minesweeper.bin', 'SEGA',
     'https://github.com/Nightwolf-47/Minesweeper-MD/releases/download/v1.1.1/minesweeper-md-111.bin',
     '8bef8734a3cbeaa9aa8988082e0afedfe3d67d530dd3b362861ead8ed3c52cf6'),
    ('paper-io.bin', 'SEGA', 'https://github.com/TomAwezome/paper-io-genesis/releases/download/1.0/paper-io.bin',
     '0b2e9d7045d3bf1f910c9a353e83bc6e7e1adf86fb52f28cbfd731cfb9173794'),
    ('dragon_blaster.sms', 'SEGA', 'https://github.com/haroldo-ok/dragon-blaster/releases/download/v1.1/'
     'dragon_blaster.v0.2.0.sms.zip',
     '6b9c97301d60467d65312af0e639fb9e8265df5e9e8cacd8f7a544081ee9138e', 'dragon_blaster.v0.2.0.sms'),
]
ABOUT = {
    '240pee.nes': ('240p Test Suite (NES) v0.23', 'Damian Yerrick (pinobatch)', 'GNU GPL-2',
                   'https://github.com/pinobatch/240p-test-mini'),
    'thwaite.nes': ('Thwaite v0.04', 'Damian Yerrick (pinobatch)', 'GNU GPL-3', 'https://github.com/pinobatch/thwaite-nes'),
    'nova.nes': ('Nova the Squirrel v1.0.6a', 'NovaSquirrel', 'GNU GPL-3',
                 'https://github.com/NovaSquirrel/NovaTheSquirrel'),
    '240pSuite.bin': ('240p Test Suite (Mega Drive / Genesis) 1.17', 'Artemio Urbina', 'GNU GPL-2',
                      'https://sourceforge.net/projects/testsuite240p/'),
    'minesweeper.bin': ('Minesweeper-MD v1.1.1', 'Nightwolf-47', 'MIT', 'https://github.com/Nightwolf-47/Minesweeper-MD'),
    'paper-io.bin': ('Paper-io Genesis 1.0', 'TomAwezome', 'GNU GPL-3', 'https://github.com/TomAwezome/paper-io-genesis'),
    'dragon_blaster.sms': ('Dragon Blaster v1.1 (Master System)', 'Haroldo O. Pinheiro (haroldo-ok)', 'MIT',
                           'https://github.com/haroldo-ok/dragon-blaster'),
}
README = (
    'Игры для RetroCE («Ретро-игры» в VestaHome)\n'
    '\n'
    'Свои игры кладите сюда: Денди (NES, *.nes) - в папку NES, Sega (*.md, *.bin, *.gen, *.smd, *.sms, *.gg) - в '
    'папку SEGA. Папку ROMs RetroCE ищет на карте памяти, USB-диске и во встроенной памяти (\\SDMemory\\ROMs, '
    '\\USBDevice\\ROMs, \\SDMMC\\ROMs), подпапки - любые, на один уровень. Сохранения - в папке saves рядом с игрой.\n'
    '\n'
    'Тестовые игры здесь - свободные (homebrew), их можно удалить:\n'
    '{list}'
    '\n'
    'Games for RetroCE (VestaHome\'s «Ретро-игры»)\n'
    '\n'
    'Put your own games here: NES (Dendy, *.nes) into the NES folder, Sega (*.md, *.bin, *.gen, *.smd, *.sms, *.gg) '
    'into the SEGA folder. RetroCE looks for the ROMs folder on the memory card, the USB disk and the built-in memory '
    '(\\SDMemory\\ROMs, \\USBDevice\\ROMs, \\SDMMC\\ROMs), any subfolders one level deep. Saves go to a saves folder beside '
    'the game.\n'
    '\n'
    'The test games here are free (homebrew); you may delete them. Title, author, licence, source code:\n'
    '{list}')


def readme():
    lines = ''.join('- %s/%s: %s, %s, %s, %s\n' % ((folder, name) + ABOUT[name]) for name, folder in
                    ((e[0], e[1]) for e in ROMS))
    return README.format(list=lines)


def fetch(entry):
    name, folder, url, sha = entry[:4]
    req = urllib.request.Request(url, headers={'User-Agent': 'curl/8'})   # (SourceForge: a page, not the file)
    data = urllib.request.urlopen(req).read()
    got = hashlib.sha256(data).hexdigest()
    if got != sha:
        raise SystemExit('%s: SHA-256 %s, wanted %s' % (name, got, sha))
    if len(entry) > 4:   # the ROM inside a release's zip (the zip's SHA-256 pinned)
        data = zipfile.ZipFile(io.BytesIO(data)).read(entry[4])
    return data


def move_old(out, name, folder):
    """the old flat layout: ROMs/<name> and its saves (ROMs/saves/<base>.*) into ROMs/<folder>/"""
    old = os.path.join(out, name)
    if os.path.exists(old):
        os.replace(old, os.path.join(out, folder, name))
    saves, base = os.path.join(out, 'saves'), os.path.splitext(name)[0]
    for f in os.listdir(saves) if os.path.isdir(saves) else []:
        if os.path.splitext(f)[0] == base:
            os.makedirs(os.path.join(out, folder, 'saves'), exist_ok=True)
            os.replace(os.path.join(saves, f), os.path.join(out, folder, 'saves', f))


def main():
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'RetroCE', 'ROMs')
    for entry in ROMS:
        name, folder = entry[:2]
        os.makedirs(os.path.join(out, folder), exist_ok=True)
        move_old(out, name, folder)
        path = os.path.join(out, folder, name)
        if not os.path.exists(path):
            with open(path, 'wb') as f:
                f.write(fetch(entry))
        print(path)
    saves = os.path.join(out, 'saves')
    if os.path.isdir(saves) and not os.listdir(saves):
        os.rmdir(saves)
    with open(os.path.join(out, 'README.txt'), 'w', encoding='utf-8-sig', newline='\r\n') as f:
        f.write(readme())
    print(os.path.join(out, 'README.txt'))


if __name__ == '__main__':
    main()
