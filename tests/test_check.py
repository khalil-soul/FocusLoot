"""Run from the repository root with python -m unittest discover -s tests."""
import unittest

from tools.check import VICE_IMPORTS, verify_linkage


class PluginLinkageTests(unittest.TestCase):
    def setUp(self):
        self.imports = {"vicehook.dll": VICE_IMPORTS, "kernel32.dll": set()}
        self.exports = {"kerosene_addon_info", "kerosene_addon_init", "kerosene_addon_shutdown",
                        "kerosene_addon_manifest", "focusloot_settings_v1"}

    def test_msvc_and_mingw(self):
        verify_linkage(self.imports, self.exports)
        verify_linkage(self.imports | {"msvcrt.dll": set()}, self.exports)

    def test_reject_missing_or_extra_dll(self):
        for imports in ({"vicehook.dll": VICE_IMPORTS}, self.imports | {"extra.dll": set()}):
            with self.assertRaisesRegex(ValueError, "dependencies"):
                verify_linkage(imports, self.exports)

    def test_reject_missing_or_extra_export(self):
        for exports in (self.exports - {"focusloot_settings_v1"}, self.exports | {"extra"}):
            with self.assertRaisesRegex(ValueError, "export mismatch"):
                verify_linkage(self.imports, exports)

    def test_reject_changed_vicehook_imports(self):
        self.imports["vicehook.dll"] = VICE_IMPORTS - {"scriptRegister"}
        with self.assertRaisesRegex(ValueError, "ViceHook import mismatch"):
            verify_linkage(self.imports, self.exports)
