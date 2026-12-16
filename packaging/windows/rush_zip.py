"""Write the same version-independent asset name the launcher verifies."""
from pathlib import Path
import os
import zipfile

stage = Path('out/rush-dist/PS4Port')
asset = Path(os.environ.get('RUSH_ZIP','out/Rush-Party-Internet.zip'))
allowed = {'_internal', 'bin', 'launcher', 'scripts', 'notes', 'licenses', 'commit.txt',
           'PS4Port.exe', 'README.md', 'PARTY.md', 'LICENSE', 'run.py', 'rush.txt'}
with zipfile.ZipFile(asset, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
    for path in sorted(stage.rglob('*')):
        rel = path.relative_to(stage)
        if rel.parts[0] not in allowed or path.is_symlink():
            raise ValueError(rel)
        if not path.is_file():
            continue
        forbidden = {'.cpk','.pkg','.pfs','.log','.sfo','.bc3','.xfbin','.prx','.sprx',
                     '.trp','.bin','.elf','.self','.dat','.key','.ini','.json','.iso','.img'}
        if (path.suffix.lower() in forbidden or
                {'sce_sys','sce_module','savedata','user','out','sim'} & {p.lower() for p in rel.parts} or
                (path.suffix.lower()=='.zip' and rel.as_posix()!='_internal/base_library.zip')):
            raise ValueError(rel)
        with path.open('rb') as entry:
            if entry.read(4)==b'\x7fCNT':
                raise ValueError(f'Unexpected package in {rel}')
        if rel.parts[0] == 'bin' and path.suffix.lower() not in {'.exe', '.dll'}:
            raise ValueError(rel)
        archive.write(path, 'Rush-Party-Internet/' + rel.as_posix())
print(asset, asset.stat().st_size)
