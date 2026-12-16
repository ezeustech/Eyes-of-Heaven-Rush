"""Run with Python 3.11+ from the repository root."""
import hashlib
from pathlib import Path
import sys
import tempfile
import zipfile
from unittest.mock import patch

sys.path.insert(0, str(Path('launcher').resolve()))
import port_launcher as ui

ui.RUSH = True
with tempfile.TemporaryDirectory() as scratch:
    root = Path(scratch)
    ui.DATA_DIR = root
    with patch.object(ui, 'import_game_controls'), patch.object(ui, 'write_input_ini', return_value=root/'input.ini'):
        for combat in (False, True):
            for mode in (False, True):
                settings = dict(ui.APP_DEFAULTS, mod_balance=combat, mod_odyssey=mode, rush_clock='native30',
                                extra_env='BB_RUSH_TIME_STOP=1 BB_ODYSSEY=1 BB_RUSH_STYLE_READY=1')
                env = ui.game_environment(settings)
                assert env['BB_ODYSSEY'] == str(int(mode))
                for key in ('BB_RUSH_BALANCE', 'BB_RUSH_TIME_STOP', 'BB_RUSH_STYLE_READY'):
                    assert env[key] == str(int(combat))
                assert env['BB_RUSH_FIXED_FPS'] == '30'
                assert env['BB_GAME_VOLUME'] == '10'
    asset = dict(name=ui.ASSET, digest='sha256:' + 'a'*64,
                 browser_download_url=f'{ui.RELEASES_PAGE}/download/v1.0.0-party.10/{ui.ASSET}')
    release = dict(tag_name='v1.0.0-party.10', prerelease=True, assets=[asset])
    assert ui.release_info(release)[0] == '1.0.0-party.10'
    def build(tag,**kw):
        changed = dict(asset,browser_download_url=f'{ui.RELEASES_PAGE}/download/{tag}/{ui.ASSET}')
        return dict(release,tag_name=tag,assets=[changed],**kw)
    assert ui.newest_party([build('v1.0.0-party.9'),build('v9.0.0-party.11',draft=True),
                            build('v5.0.0',prerelease=False),release,build('v1.0.0-party.11',prerelease=False)])[0]=='1.0.0-party.10'
    assert not ui.version_tuple('0.1.0-party.9') >= ui.version_tuple('0.1.0-party.10')
    for wrong in (dict(digest=''), dict(name='other.zip'), dict(browser_download_url='https://example.com/')):
        try:
            ui.release_info(dict(release, assets=[dict(asset, **wrong)]))
        except ValueError:
            continue
        raise AssertionError('Accepted invalid asset')
    for bad in ('../bad', 'user/save', 'out/file', 'bin/c:bad', 'bin/..\\bad', 'launcher_settings.json', ''):
        file = root/'check.zip'
        with zipfile.ZipFile(file, 'w') as package:
            for item in ['PS4Port.exe', 'run.py', 'rush.txt', 'bin/bb-probe.exe', bad]:
                if item:
                    package.writestr('Rush-Party-Internet/'+item, b'x')
        try:
            ui.extract_update(file, 'b'*64)
        except OSError:
            pass
        else:
            raise AssertionError('Accepted invalid checksum')
        try:
            folder = ui.extract_update(file, hashlib.sha256(file.read_bytes()).hexdigest())
        except OSError:
            assert bad
        else:
            assert not bad and (folder/'run.py').is_file()
    install = root/'game'
    install.mkdir()
    (install/'user').mkdir()
    (install/'user/save').write_bytes(b'profile')
    (install/'PS4Port.exe').write_bytes(b'old')
    (install/'rush.txt').write_bytes(b'old')
    (install/'launcher_settings.json').write_bytes(b'settings')
    original = ui.shutil.copy2

    def simulate_lock(src, dest):
        if src.name == 'run.py':
            raise PermissionError('Locked file')
        return original(src, dest)

    with patch.object(ui.shutil, 'copy2', simulate_lock):
        try:
            ui.apply_release(folder, install)
        except PermissionError:
            pass
        else:
            raise AssertionError('Expected rollback')
    assert (install/'PS4Port.exe').read_bytes() == b'old'
    assert not (install/'bin/bb-probe.exe').exists()
    ui.apply_release(folder, install)
    assert (install/'PS4Port.exe').read_bytes() == b'x'
    assert (install/'user/save').read_bytes() == b'profile'
    assert (install/'launcher_settings.json').read_bytes() == b'settings'
print('Mod combinations, timing defaults, verified releases, rollback and save preservation passed.')
