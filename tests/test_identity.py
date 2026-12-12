import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ANDROID_NS = "{http://schemas.android.com/apk/res/android}"


class IdentityTest(unittest.TestCase):
    def test_manifest_uses_rm_label_and_native_library(self):
        root = ET.parse(ROOT / "app/src/main/AndroidManifest.xml").getroot()
        application = root.find("application")
        self.assertIsNotNone(application)
        self.assertEqual(application.get(ANDROID_NS + "label"), "RM")

        activities = application.findall("activity")
        self.assertGreaterEqual(len(activities), 2)
        self.assertTrue(all(activity.get(ANDROID_NS + "label") == "RM"
                            for activity in activities))
        native_activity = None
        for activity in activities:
            metadata = {
                item.get(ANDROID_NS + "name"): item.get(ANDROID_NS + "value")
                for item in activity.findall("meta-data")
            }
            if metadata.get("android.app.lib_name") == "rm":
                native_activity = activity
                break
        self.assertIsNotNone(native_activity)
        self.assertEqual(native_activity.get(ANDROID_NS + "name"),
                         "android.app.NativeActivity")
        self.assertEqual(application.get(ANDROID_NS + "hasCode"), "true")
        launcher = activities[0]
        self.assertEqual(launcher.get(ANDROID_NS + "name"), ".HomeActivity")
        self.assertNotIn("Frontline Command",
                         (ROOT / "app/src/main/AndroidManifest.xml")
                         .read_text(encoding="utf-8"))

    def test_cmake_and_gradle_use_rm_build_identity(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("project(RM ", cmake)
        self.assertIn('OUTPUT_NAME "rm"', cmake)
        self.assertNotIn("Engine Preview's", cmake)

        gradle = (ROOT / "app/build.gradle").read_text(encoding="utf-8")
        self.assertIn("namespace 'dev.mimr5445.rm'", gradle)
        # D-002 is deliberately separate from the visible/build identity.
        self.assertIn("applicationId 'com.frontlinecommand.game'", gradle)

    def test_ci_artifact_uses_rm_identity(self):
        workflow = (ROOT / ".github/workflows/android.yml").read_text(
            encoding="utf-8")
        self.assertIn("name: rm-release-apk-${{ github.run_number }}", workflow)
        self.assertNotIn("name: frontline-command-release-apk-", workflow)

    def test_user_visible_native_strings_do_not_use_old_identity(self):
        checked = [
            "app/src/main/cpp/Engine/Core/Logger/Logger.cpp",
            "app/src/main/cpp/Engine/Render/Vulkan/VulkanRenderer.cpp",
            "app/src/main/cpp/Platform/Android/FallbackScreen.cpp",
            "app/src/main/cpp/Platform/Android/native/AndroidApp.cpp",
        ]
        for relative in checked:
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertNotIn("Engine Preview", text, relative)
            self.assertNotIn("ENGINE PREVIEW", text, relative)
            self.assertNotIn("[EnginePreview]", text, relative)
            self.assertNotIn("Frontline Command NativeActivity", text, relative)

        renderer = (ROOT / checked[1]).read_text(encoding="utf-8")
        self.assertIn('pApplicationName = "RM"', renderer)
        self.assertIn('pEngineName = "RM Native Core"', renderer)
        fallback = (ROOT / checked[2]).read_text(encoding="utf-8")
        self.assertIn('"RM", titleY', fallback)
        logger = (ROOT / checked[0]).read_text(encoding="utf-8")
        self.assertIn('"[RM][%s]', logger)


if __name__ == "__main__":
    unittest.main()