import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import compile_shaders  # noqa: E402


class ShaderBuildTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.shader_dir = Path(self.temp.name)
        for source in compile_shaders.DEFAULT_SOURCE_DIR.iterdir():
            if source.suffix in {".vert", ".frag", ".comp"} or \
                    source.name.endswith("Shaders.h"):
                shutil.copy2(source, self.shader_dir / source.name)

    def tearDown(self):
        self.temp.cleanup()

    def check(self):
        return compile_shaders.check_headers(self.shader_dir, self.shader_dir)

    def test_real_repository_headers_match_glsl_sources(self):
        errors = compile_shaders.check_headers(
            compile_shaders.DEFAULT_SOURCE_DIR,
            compile_shaders.DEFAULT_SOURCE_DIR,
        )
        self.assertEqual(errors, [])

    def test_cli_check_succeeds_without_a_shader_compiler(self):
        result = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "compile_shaders.py"), "--check"],
            capture_output=True, text=True, check=False,
            cwd=str(ROOT),
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Shader header check OK", result.stdout)

    def test_cli_check_fails_when_a_source_changes(self):
        source = self.shader_dir / "shadow.vert"
        source.write_text(source.read_text(encoding="utf-8") +
                          "\n// ungenerated source change\n", encoding="utf-8")
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "tools" / "compile_shaders.py"),
                "--source-dir", str(self.shader_dir),
                "--check",
            ],
            capture_output=True, text=True, check=False,
            cwd=str(ROOT),
        )
        self.assertEqual(result.returncode, 1)
        self.assertIn("Source-SHA256 is stale", result.stderr)

    def test_manifest_covers_every_glsl_source(self):
        actual = {
            path.name for pattern in ("*.vert", "*.frag", "*.comp")
            for path in compile_shaders.DEFAULT_SOURCE_DIR.glob(pattern)
        }
        self.assertEqual(actual, set(compile_shaders.manifest_sources()))

    def test_source_change_makes_header_check_fail(self):
        source = self.shader_dir / "triangle.vert"
        source.write_text(source.read_text(encoding="utf-8") +
                          "\n// ungenerated source change\n", encoding="utf-8")
        errors = self.check()
        self.assertTrue(any("Source-SHA256 is stale" in error for error in errors),
                        errors)

    def test_header_body_change_makes_check_fail(self):
        header = self.shader_dir / "MeshShaders.h"
        text = header.read_text(encoding="utf-8")
        self.assertIn("0x07230203u", text)
        header.write_text(text.replace("0x07230203u", "0x07230204u", 1),
                          encoding="utf-8")
        errors = self.check()
        self.assertTrue(any("Array-SHA256 does not match" in error
                            for error in errors), errors)

    def test_missing_generated_header_fails_check(self):
        (self.shader_dir / "ShadowShaders.h").unlink()
        errors = self.check()
        self.assertTrue(any("missing generated header" in error
                            for error in errors), errors)

    def test_cmake_compiles_into_build_tree_and_target_uses_it(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("tools/compile_shaders.py", cmake)
        self.assertIn("--compiler-kind", cmake)
        self.assertIn("add_custom_target(engine_shaders", cmake)
        self.assertIn("add_dependencies(engine_preview engine_shaders)", cmake)
        self.assertIn('"${SHADER_GENERATED_ROOT}"', cmake)

        internal = (ROOT / "app/src/main/cpp/Engine/Render/Vulkan/"
                    "VulkanInternal.h").read_text(encoding="utf-8")
        for group in compile_shaders.GROUPS:
            self.assertIn("#include <GeneratedShaders/%s>" % group.header,
                          internal)
        self.assertNotIn(
            '#include "Engine/Render/Vulkan/Shaders/MeshShaders.h"', internal)


if __name__ == "__main__":
    unittest.main()