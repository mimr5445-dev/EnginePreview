import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import check_layers  # noqa: E402


class LayerCheckTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def write(self, relative, content):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def scan(self):
        return check_layers.check_layers(self.root)

    def test_real_repository_passes_with_only_documented_exceptions(self):
        result = check_layers.check_layers(ROOT)
        self.assertGreater(result.files_scanned, 50)
        self.assertEqual(result.violations, ())
        self.assertEqual(set(result.allowances_used),
                         check_layers.TRANSITIONAL_ALLOWANCES)

    def test_vulkan_translation_units_stay_within_module_budget(self):
        vulkan = ROOT / "app/src/main/cpp/Engine/Render/Vulkan"
        sources = sorted(vulkan.glob("Vulkan*.cpp"))
        self.assertGreaterEqual(len(sources), 6)
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        for source in sources:
            self.assertLessEqual(
                len(source.read_text(encoding="utf-8").splitlines()), 900,
                f"{source.name} exceeds the M-04 900-line limit",
            )
            self.assertIn(source.name, cmake, f"{source.name} is missing from CMake")
        internal = vulkan / "VulkanInternal.h"
        self.assertLessEqual(len(internal.read_text(encoding="utf-8").splitlines()), 900)

    def test_engine_cannot_include_platform_or_samples(self):
        self.write("app/src/main/cpp/Engine/Core/BadPlatform.h",
                   '#include "Platform/Android/GameAudio.h"\n')
        self.write("app/src/main/cpp/Engine/Core/BadSample.h",
                   '#include "samples/frontline_command/TacticsGame.h"\n')
        result = self.scan()
        self.assertEqual(len(result.violations), 2)
        self.assertEqual({v.target_layer for v in result.violations},
                         {"platform", "sample"})

    def test_engine_cannot_include_android_api(self):
        self.write("app/src/main/cpp/Engine/Core/BadAndroid.h",
                   "#include <android/native_window.h>\n")
        result = self.scan()
        self.assertEqual(len(result.violations), 1)
        self.assertEqual(result.violations[0].target_layer, "android-api")

    def test_render_platform_and_samples_reject_new_upward_dependencies(self):
        self.write("app/src/main/cpp/Engine/Render/Vulkan/Bad.cpp",
                   '#include "Platform/Android/GameAudio.h"\n')
        self.write("app/src/main/cpp/Platform/Android/Bad.cpp",
                   '#include "samples/frontline_command/TacticsGame.h"\n')
        self.write("samples/frontline_command/android/Bad.cpp",
                   '#include "Platform/Android/GameAudio.h"\n')
        result = self.scan()
        self.assertEqual(len(result.violations), 3)
        self.assertEqual({v.source_layer for v in result.violations},
                         {"render", "platform", "sample"})

    def test_relative_same_layer_include_is_allowed(self):
        self.write("samples/frontline_command/Thing.h", "#pragma once\n")
        self.write("samples/frontline_command/Thing.cpp",
                   '#include "Thing.h"\n')
        self.write("app/src/main/cpp/Engine/Core/Math/Vec.h", "#pragma once\n")
        self.write("app/src/main/cpp/Engine/Core/Math/Use.cpp",
                   '#include "Vec.h"\n')
        result = self.scan()
        self.assertEqual(result.violations, ())

    def test_generated_shader_headers_belong_to_render_layer(self):
        self.write("app/src/main/cpp/Engine/Core/BadShader.h",
                   '#include <GeneratedShaders/MeshShaders.h>\n')
        self.write("app/src/main/cpp/Engine/Render/Vulkan/GoodShader.h",
                   '#include <GeneratedShaders/MeshShaders.h>\n')
        result = self.scan()
        self.assertEqual(len(result.violations), 1)
        self.assertEqual(result.violations[0].source_layer, "engine")
        self.assertEqual(result.violations[0].target_layer, "render")

    def test_comments_do_not_create_dependencies(self):
        self.write("app/src/main/cpp/Engine/Core/Comment.h",
                   '/*\n#include "Platform/Android/GameAudio.h"\n*/\n'
                   '// #include "samples/frontline_command/TacticsGame.h"\n'
                   '#include <vector>\n')
        result = self.scan()
        self.assertEqual(result.violations, ())

    def test_allowances_are_exact_and_do_not_hide_new_edges(self):
        self.write("app/src/main/cpp/Platform/Android/GameAudio.h",
                   '#include "samples/frontline_command/TacticsGame.h"\n'
                   '#include "samples/frontline_command/Other.h"\n')
        result = self.scan()
        self.assertEqual(len(result.violations), 1)
        self.assertEqual(result.violations[0].include,
                         "samples/frontline_command/Other.h")
        self.assertEqual(result.allowances_used, (
            ("app/src/main/cpp/Platform/Android/GameAudio.h",
             "samples/frontline_command/TacticsGame.h"),
        ))

    def test_cli_exit_status_matches_scan_result(self):
        script = ROOT / "tools" / "check_layers.py"
        valid = subprocess.run(
            [sys.executable, str(script), "--root", str(self.root)],
            capture_output=True, text=True, check=False)
        self.assertEqual(valid.returncode, 0, valid.stderr)
        self.assertIn("Layer check OK", valid.stdout)

        self.write("app/src/main/cpp/Engine/Core/Bad.h",
                   '#include "samples/frontline_command/TacticsGame.h"\n')
        invalid = subprocess.run(
            [sys.executable, str(script), "--root", str(self.root)],
            capture_output=True, text=True, check=False)
        self.assertEqual(invalid.returncode, 1)
        self.assertIn("engine -> sample", invalid.stderr)
        self.assertIn("Bad.h:1", invalid.stderr)


if __name__ == "__main__":
    unittest.main()
