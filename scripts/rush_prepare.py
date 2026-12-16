"""Prepare local mod data without writing into the game folder."""
import hashlib
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile

scripts = Path(__file__).resolve().parent
tools = scripts if (scripts/'rush_archive.py').exists() else scripts.parent/'tools'
sys.path.insert(0, str(tools))


def generate_art(binary):
    sizes = {'art': 270971076, 'skins': 164626436, 'palettes': 6942073}
    overlay = os.getenv('BB_RUSH_ENGLISH_CACHE')
    stamp = binary/'odyssey-art.sha256'
    key = hashlib.sha256((tools/'odyssey_art.py').read_bytes() +
                         (Path(overlay).read_bytes() if overlay else b'')).hexdigest()
    ready = all((binary/f'odyssey-{name}.bin').is_file() and
           (binary/f'odyssey-{name}.bin').stat().st_size == length
           for name, length in sizes.items())
    if ready and stamp.is_file() and stamp.read_text() == key:
        return
    print('Building Odyssey portraits and outfit previews from your game...')
    with tempfile.TemporaryDirectory(dir=binary) as scratch:
        os.environ['RUSH_CACHE'] = scratch
        if ready:
            runpy.run_path(str(tools/'odyssey_art.py'))
            art = Path(scratch)/'odyssey-art.bin'
            if art.stat().st_size != sizes['art']:
                raise ValueError('Unexpected Odyssey artwork layout.')
            art.replace(binary/art.name)
            stamp.write_text(key)
            return
        for step in ('art', 'skins', 'palette_index'):
            runpy.run_path(str(tools/f'odyssey_{step}.py'))
        subprocess.run([str(binary/'odyssey-palette.exe')], cwd=scratch, check=True,
                       creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        work = Path(scratch)
        for name, length in sizes.items():
            path = work/f'odyssey-{name}.bin'
            data = path.with_suffix('.tmp') if name == 'palettes' else path
            if data.stat().st_size != length:
                raise ValueError(f'Unexpected {name} data. Check the EU 1.00 game folder.')
            data.replace(binary/path.name)
        stamp.write_text(key)


def generate_combat(stock, output):
    if not __debug__:
        raise RuntimeError('Archive validation is required')
    if stock.stat().st_size != 3114292848:
        raise ValueError('Rush Combat requires a clean EU 1.00 data0.cpk.')
    stamp = output.with_suffix('.sha256')
    key = hashlib.sha256((tools/'heaven_fast.py').read_bytes() +
                         str((stock.resolve(), stock.stat().st_mtime_ns)).encode()).hexdigest()
    if output.is_file() and stamp.is_file() and stamp.read_text() == f'{key} {output.stat().st_size}':
        return
    import heaven_fast as tuning
    print('Building Rush Combat in a separate copy. Your original files stay unchanged.')
    edits, _ = tuning.plan()
    header, tail = tuning.build(edits)
    output.parent.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(output.parent).free < stock.stat().st_size + len(tail):
        raise OSError('Rush Combat needs 3 GB free for its archive. Free space or disable the mod.')
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        temp = Path(scratch)/'cache.cpk'
        shutil.copyfile(stock, temp)
        with temp.open('r+b') as dest:
            dest.write(header)
            dest.seek(0, 2)
            dest.write(tail)
        tuning.target = temp
        tuning.verify(edits)
        temp.replace(output)
        stamp.write_text(f'{key} {output.stat().st_size}')


def main(game, binary, output):
    stock = game/'data/sim/data0.cpk'
    os.environ.update(RUSH_SOURCE=str(stock), RUSH_TARGET=str(stock))
    if os.environ.get('BB_ODYSSEY') == '1':
        generate_art(binary)
    if os.environ.get('BB_RUSH_BALANCE') == '1' and not (game/'Rush-fast-backup/restore.json').is_file():
        generate_combat(stock, output)


if __name__ == '__main__':
    main(*(Path(p).resolve() for p in sys.argv[1:]))
