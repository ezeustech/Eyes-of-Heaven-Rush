"""Build local data from a user's own supported EU dump. Never upload package data."""
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import urllib.request
import zipfile

TOOL = 'orbis-cli-0.6.0-x86_64-pc-windows-msvc'
URL = f'https://github.com/Antti/orbis/releases/download/v0.6.0/{TOOL}.zip'
ZIP_HASH = '9cc8f9e420a262b62a30f68ad5c5220b2641392ad81cd60c3beb1cbc59b075d0'
EXE_HASH = '41fc9fda5a48e472d676c7a07489bdfc1bdeec5758ff400822d80288480a2e90'
NO_WINDOW = getattr(subprocess,'CREATE_NO_WINDOW',0)


def download_tool(folder):
    request = urllib.request.Request(URL,headers={'User-Agent':'Rush-Party-Setup'})
    with urllib.request.urlopen(request,timeout=45) as response:
        blob = response.read(4*1024*1024)
    if hashlib.sha256(blob).hexdigest()!=ZIP_HASH:
        raise ValueError('Orbis download failed verification. Check your connection and try again.')
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        data = z.read(f'{TOOL}/orbis.exe')
    if hashlib.sha256(data).hexdigest()!=EXE_HASH:
        raise ValueError('Orbis executable failed verification.')
    exe = folder/'orbis.exe'
    exe.write_bytes(data)
    return exe


def validate(info):
    app = info.get('application') or {}
    if (app.get('title_id'),app.get('category'),app.get('app_version'))!=('CUSA04909','gd','01.00'):
        raise ValueError('Choose the EU CUSA04909 version 1.00 base game. Other regions, patches and DLC are unsupported.')


def import_game(pkg,parent,port,data,command,env,report,log):
    pkg,parent = Path(pkg).resolve(),Path(parent).resolve()
    if pkg.suffix.lower()!='.pkg' or not pkg.is_file() or not parent.is_dir():
        raise ValueError('Select a local PS4 PKG and a writable destination folder.')
    if parent.is_relative_to(port.resolve()) or parent.is_relative_to((data/'out').resolve()):
        raise ValueError('Choose a folder outside Rush so the game stays separate from launcher files.')
    report('1 / 4    Downloading and verifying Orbis…')
    with tempfile.TemporaryDirectory(prefix='rush-tool-') as temp:
        exe = download_tool(Path(temp))
        def tool(*args):
            return subprocess.run([str(exe),*map(str,args)],cwd=temp,stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE,stderr=subprocess.PIPE,creationflags=NO_WINDOW)
        report('2 / 4    Checking region and version…')
        details = tool('info',pkg,'--json')
        if details.returncode:
            raise ValueError('Cannot read this PKG. Try a supported base game or an extracted folder.')
        validate(json.loads(details.stdout))
        listing = tool('list',pkg,'--json')
        if listing.returncode:
            raise ValueError('Cannot read the game data. Select your own supported dump or an extracted folder.')
        items = json.loads(listing.stdout)['items']
        sizes = {item['path']:int(item['size']) for item in items if item['kind']=='file'}
        if sizes.get('data/sim/data0.cpk')!=3114292848 or not sizes.get('eboot.bin'):
            raise ValueError('The game archive is missing or modified. Use a clean EU 1.00 base game.')
        gib = 1024**3
        required = sum(sizes.values())+gib//2
        same = parent.drive.casefold()==data.resolve().drive.casefold()
        if shutil.disk_usage(parent).free < required+(5*gib if same else 0) or shutil.disk_usage(data).free < 5*gib:
            raise OSError(f'Allow {required/gib:.1f} GiB for the extracted game plus 5 GiB on the launcher drive.')
        report(f'3 / 4    Extracting {sum(sizes.values())/gib:.1f} GiB locally. This can take several minutes…')
        with tempfile.TemporaryDirectory(dir=parent,prefix='.rush-build-') as work:
            extracted = Path(work)/'game'
            paths = ['data','sce_module','eboot.bin','sce_sys/param.sfo']
            paths.extend(name for name in ('sce_sys/trophy/trophy00.trp','sce_sys/icon0.png','sce_sys/pic1.png')
                         if name in sizes)
            filters = [arg for name in paths for arg in ('--path',name)]
            result = tool('extract',pkg,'--quiet','--output',extracted,*filters)
            if result.returncode:
                log(result.stderr.decode('utf8','replace')[-1500:])
                raise ValueError('Could not extract this package. Use your own supported dump with readable files or select an extracted game folder.')
            for name in ('eboot.bin','sce_sys/param.sfo','data/sim/data0.cpk'):
                if not (extracted/name).is_file():
                    raise ValueError(f'Incomplete game. Missing {name}.')
            if not (extracted/'sce_module').is_dir():
                raise ValueError('Incomplete game. Missing sce_module.')
            target = parent/'Eyes of Heaven - CUSA04909'
            if target.exists():
                target = parent/('Eyes of Heaven - CUSA04909 - '+Path(work).name[-8:])
            extracted.rename(target)
    report('4 / 4    Preparing runtime and mod files on this PC…')
    log(f'Game folder: {target}\n')
    env = dict(env, BB_GAME_DIR=str(target), BB_DATA_DIR=str(data), BB_RUSH_BALANCE='1',
               BB_ODYSSEY='1', BB_EXE='eboot.bin', PYTHONUTF8='1', PYTHONUNBUFFERED='1')
    with subprocess.Popen([*command,'--prepare-only'],cwd=port,env=env,stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=NO_WINDOW) as proc:
        for line in proc.stdout:
            log(line.decode('utf8','replace'))
        if proc.wait():
            raise ValueError(f'Preparation failed. Check Log and confirm that the executable and modules are readable EU 1.00 dumps. Extracted files remain in {target}.')
    return target
