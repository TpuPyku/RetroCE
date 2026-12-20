"""make_src.py - RetroCE's own code, MIT licence (LICENSE-MIT). Puts the files that go to the unit with the programs
into the build output folder RetroCE/ (beside RetroCE.exe, RetroMD.exe, VestaPad.dll):

- RetroCE-src.zip: the full source - git archive of this repo's HEAD + the VestaCore submodule at the commit HEAD
  records, under RetroCE/ (no exe, dll, pyc, ROMs). PicoDrive's licence wants the changed core's source shipped with
  RetroMD.exe, the GPL the same for RetroCE.exe.
- LICENSE.txt (GPL-3), LICENSE-MIT.txt (our own code), COPYING-PicoDrive.txt (RetroMD.exe).

The same HEAD gives the same zip (the entries' times from the commits). Run it after the commit (python
tools/make_src.py from the repo); it warns when the working tree has changes the zip would not hold.
"""
import io
import os
import subprocess
import sys
import tarfile
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'RetroCE')
SKIP_EXT = ('.exe', '.dll', '.pyc', '.nes')
LICENCES = (('LICENSE', 'LICENSE.txt'), ('LICENSE-MIT', 'LICENSE-MIT.txt'),
            (os.path.join('native', 'md', 'COPYING'), 'COPYING-PicoDrive.txt'))


def git(args, cwd=ROOT):
    return subprocess.run(['git'] + args, cwd=cwd, check=True, stdout=subprocess.PIPE).stdout


def keep(name):
    """an archive entry shipped: no programs, compiled Python, ROMs (git holds no ROMs; a ROMs/ folder skipped)"""
    low = name.lower()
    return not low.endswith(SKIP_EXT) and '__pycache__' not in low and 'roms/' not in low


def entries(tar_bytes, prefix):
    with tarfile.open(fileobj=io.BytesIO(tar_bytes)) as t:
        for m in t.getmembers():
            if m.isfile() and keep(m.name):
                yield prefix + m.name, m.mtime, t.extractfile(m).read()


def source_zip():
    core = git(['rev-parse', 'HEAD:core']).decode().strip()
    files = list(entries(git(['archive', '--format=tar', 'HEAD']), 'RetroCE/'))
    files += entries(git(['archive', '--format=tar', core], os.path.join(ROOT, 'core')), 'RetroCE/core/')
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, mtime, data in sorted(files):
            info = zipfile.ZipInfo(name, date_time=time.gmtime(mtime)[:6])
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    return buf.getvalue(), len(files)


def main():
    if git(['status', '--porcelain', '--untracked-files=no']).strip():
        print('make_src: warning - uncommitted changes, the zip holds HEAD only', file=sys.stderr)
    data, n = source_zip()
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, 'RetroCE-src.zip'), 'wb') as f:
        f.write(data)
    for src, dst in LICENCES:
        with open(os.path.join(ROOT, src), 'rb') as f, open(os.path.join(OUT, dst), 'wb') as g:
            g.write(f.read())
    print('make_src: RetroCE-src.zip (%d files, %d bytes), %s' % (n, len(data), ', '.join(d for _, d in LICENCES)))


if __name__ == '__main__':
    main()
