import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ANDROID_NS = "{http://schemas.android.com/apk/res/android}"
JAVA = ROOT / "app/src/main/java/dev/mimr5445/rm"


class ApplicationShellTest(unittest.TestCase):
    def test_manifest_has_android_shell_and_native_viewport(self):
        application = ET.parse(
            ROOT / "app/src/main/AndroidManifest.xml").getroot().find("application")
        activities = application.findall("activity")
        names = [activity.get(ANDROID_NS + "name") for activity in activities]
        self.assertIn(".HomeActivity", names)
        self.assertIn(".SettingsActivity", names)
        self.assertIn(".DiagnosticsActivity", names)
        self.assertIn("android.app.NativeActivity", names)
        launcher = activities[names.index(".HomeActivity")]
        action = launcher.find("intent-filter/action")
        self.assertEqual(action.get(ANDROID_NS + "name"),
                         "android.intent.action.MAIN")

    def test_android_shell_is_bilingual_and_has_no_preview_copy(self):
        expected = ["HomeActivity.java", "CatalogActivity.java",
                    "SettingsActivity.java", "DiagnosticsActivity.java",
                    "SceneCatalog.java", "EngineSettings.java"]
        for name in expected:
            path = JAVA / name
            self.assertTrue(path.is_file(), name)
            text = path.read_text(encoding="utf-8")
            self.assertNotIn("Preview", text, name)
            self.assertNotIn("preview", text, name)
        home = (JAVA / "HomeActivity.java").read_text(encoding="utf-8")
        self.assertIn("محرك RM", home)
        self.assertIn("RM Engine", home)
        settings = (JAVA / "SettingsActivity.java").read_text(encoding="utf-8")
        self.assertIn("العربية", settings)
        self.assertIn("English", settings)
        self.assertIn("حساسية الكاميرا", settings)

    def test_scene_ids_match_between_android_shell_and_cpp_catalog(self):
        java = (JAVA / "SceneCatalog.java").read_text(encoding="utf-8")
        cpp = (ROOT / "app/src/main/cpp/Engine/Application/AppModel.h").read_text(
            encoding="utf-8")
        java_ids = set(re.findall(r'new SceneInfo\("([a-z]+)"', java))
        cpp_ids = set(re.findall(r'\{"([a-z]+)", "', cpp))
        self.assertEqual(java_ids, {"material", "earth", "terrain", "vehicle",
                                    "vfx", "frontline"})
        self.assertEqual(java_ids, cpp_ids)

    def test_settings_schema_is_shared_with_native_engine(self):
        java = (JAVA / "EngineSettings.java").read_text(encoding="utf-8")
        cpp = (ROOT / "app/src/main/cpp/Engine/Application/AppModel.cpp").read_text(
            encoding="utf-8")
        platform = (ROOT / "app/src/main/cpp/Platform/Android/native/"
                    "AndroidSettings.cpp").read_text(encoding="utf-8")
        keys = ["language", "quality", "background", "camera_sensitivity",
                "sound", "show_metrics", "last_scene"]
        for key in keys:
            self.assertIn('"' + key + '"', java)
            self.assertIn('"' + key + '"', cpp)
        self.assertIn('"rm_engine_settings.txt"', java)
        self.assertIn('"/rm_engine_settings.txt"', platform)

    def test_native_scene_names_are_products_not_previews(self):
        for relative in ["app/src/main/cpp/Platform/Android/native/PreviewScenes.cpp",
                         "app/src/main/cpp/Platform/Android/native/VfxScene.cpp"]:
            text = (ROOT / relative).read_text(encoding="utf-8")
            for name in re.findall(r'CreateScene\("([^"]+)"\)', text):
                self.assertNotIn("Preview", name)
                self.assertNotIn("preview", name)
        expected = ["PBR Material Studio", "Earth Orbit", "Terrain Explorer",
                    "Vehicle Dynamics", "VFX Studio"]
        for title in expected:
            self.assertIn(title, (ROOT / "app/src/main/cpp/Platform/Android/native/"
                                  "PreviewScenes.cpp").read_text(encoding="utf-8") +
                          (ROOT / "app/src/main/cpp/Platform/Android/native/"
                           "VfxScene.cpp").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
