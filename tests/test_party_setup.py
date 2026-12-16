"""Offline setup and automatic update regression tests."""
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'launcher'))
import port_launcher as app
import rush_import


class SetupTests(unittest.TestCase):
    def test_supported_package(self):
        base = dict(title_id='CUSA04909', category='gd', app_version='01.00')
        rush_import.validate(dict(application=base))
        for change in (dict(title_id='CUSA00000'),dict(category='gp'),dict(app_version='01.01')):
            with self.assertRaises(ValueError):
                rush_import.validate(dict(application=dict(base,**change)))

    def test_update_waits_for_idle(self):
        ui = object.__new__(app.Launcher)
        ui.importing,ui.updating,ui.process = True,False,None
        ui.var = Mock()
        ui.var.return_value.get.return_value = True
        ui.party_page = Mock()
        ui.party_page.active.return_value = False
        ui.install_update = Mock()
        ui.pending_install = ('0.1.0-party.4','asset','page')
        ui.try_auto_install()
        ui.importing,ui.process = False,True
        ui.try_auto_install()
        ui.process = None
        ui.party_page.active.return_value = True
        ui.try_auto_install()
        ui.install_update.assert_not_called()
        ui.party_page.active.return_value = False
        ui.try_auto_install()
        ui.try_auto_install()
        ui.install_update.assert_called_once_with('0.1.0-party.4','asset','page',automatic=True)
        ui.pending_install = ('0.1.0-party.5','asset','page')
        ui.var.return_value.get.return_value = False
        ui.try_auto_install()
        self.assertEqual(ui.install_update.call_count,1)

    def test_changed_tool_is_rejected(self):
        with patch('urllib.request.urlopen') as mock:
            mock.return_value.__enter__.return_value.read.return_value=b'not the pinned tool'
            with self.assertRaises(ValueError):
                rush_import.download_tool(Path.cwd())


if __name__=='__main__':
    unittest.main()
