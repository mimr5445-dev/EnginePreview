#!/usr/bin/env python3
"""Compile the renderer's GLSL sources into SPIR-V C++ headers.

The checked-in ``*Shaders.h`` files are generated evidence, never edited by
hand.  Each one records the SHA-256 of every GLSL source and of every embedded
SPIR-V array, so ``--check`` detects a stale header without depending on the
compiler version installed on the machine.

CMake compiles the GLSL into a build-tree include directory on every build.
Consequently a stale checked-in header cannot change the APK, while CI still
fails when those headers were not regenerated alongside their GLSL sources.
"""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from typing import Dict, List, Mapping, Sequence, Tuple

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_SOURCE_DIR = ROOT / "app/src/main/cpp/Engine/Render/Vulkan/Shaders"
NAMESPACE = "EnginePreview::Graphics::Vulkan::Shaders"
SPIRV_MAGIC = 0x07230203


@dataclass(frozen=True)
class ShaderSource:
    filename: str
    array_name: str

    @property
    def stage(self) -> str:
        return {
            ".vert": "vertex",
            ".frag": "fragment",
            ".comp": "compute",
        }[Path(self.filename).suffix]


@dataclass(frozen=True)
class ShaderGroup:
    header: str
    sources: Tuple[ShaderSource, ...]


GROUPS: Tuple[ShaderGroup, ...] = (
    ShaderGroup("MeshShaders.h", (
        ShaderSource("mesh.vert", "kMeshVertex"),
        ShaderSource("mesh.frag", "kMeshFragment"),
    )),
    ShaderGroup("ParticleShaders.h", (
        ShaderSource("particle.vert", "kParticleVertex"),
        ShaderSource("particle.frag", "kParticleFragment"),
        ShaderSource("particle.comp", "kParticleCompute"),
    )),
    ShaderGroup("ShadowShaders.h", (
        ShaderSource("shadow.vert", "kShadowVertex"),
    )),
    ShaderGroup("TriangleShaders.h", (
        ShaderSource("triangle.vert", "kTriangleVertex"),
        ShaderSource("triangle.frag", "kTriangleFragment"),
    )),
)

SOURCE_RE = re.compile(r"^// Source-SHA256 (\S+) ([0-9a-f]{64})$", re.MULTILINE)
ARRAY_META_RE = re.compile(
    r"^// Array-SHA256 (\S+) ([0-9a-f]{64}) words=(\d+)$", re.MULTILINE)
ARRAY_RE = re.compile(
    r"inline constexpr std::uint32_t (k\w+)\[\] = \{(.*?)\};", re.DOTALL)
WORD_RE = re.compile(r"0x([0-9a-fA-F]+)u")


class ShaderError(RuntimeError):
    pass


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_words(words: Sequence[int]) -> str:
    return sha256_bytes(struct.pack("<%dI" % len(words), *words))


def manifest_sources() -> Dict[str, str]:
    """Return source filename -> header name for every manifest entry."""
    return {
        source.filename: group.header
        for group in GROUPS
        for source in group.sources
    }


def compiler_kind(path: Path) -> str:
    name = path.name.lower()
    if "glslc" in name:
        return "glslc"
    if "glslang" in name:
        return "glslangValidator"
    raise ShaderError(
        "cannot infer shader compiler type from %s; pass --compiler-kind" % path)


def find_compiler() -> Tuple[Path, str]:
    for name in ("glslc", "glslangValidator"):
        found = shutil.which(name)
        if found:
            path = Path(found)
            return path, compiler_kind(path)
    raise ShaderError(
        "no GLSL compiler found; install the Android NDK (glslc in "
        "shader-tools) or glslangValidator, or pass --compiler")


def compile_shader(compiler: Path, kind: str, source: Path, output: Path) -> List[int]:
    stage = source.suffix
    if kind == "glslc":
        stage_name = {".vert": "vertex", ".frag": "fragment", ".comp": "compute"}[stage]
        command = [
            str(compiler),
            "--target-env=vulkan1.0",
            "-fshader-stage=" + stage_name,
            "-o", str(output),
            str(source),
        ]
    elif kind == "glslangValidator":
        stage_name = {".vert": "vert", ".frag": "frag", ".comp": "comp"}[stage]
        command = [
            str(compiler),
            "-V",
            "-S", stage_name,
            "--target-env", "vulkan1.0",
            "-o", str(output),
            str(source),
        ]
    else:
        raise ShaderError("unsupported shader compiler kind: %s" % kind)

    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise ShaderError(
            "shader compilation failed for %s:\n%s%s" %
            (source.name, result.stdout, result.stderr))
    data = output.read_bytes()
    if len(data) < 20 or len(data) % 4:
        raise ShaderError("compiler produced invalid SPIR-V for %s" % source.name)
    words = list(struct.unpack("<%dI" % (len(data) // 4), data))
    if words[0] != SPIRV_MAGIC:
        raise ShaderError("compiler produced bad SPIR-V magic for %s" % source.name)
    return words


def compile_all(compiler: Path, kind: str, source_dir: Path,
                work_dir: Path) -> Dict[str, Dict[str, List[int]]]:
    compiled: Dict[str, Dict[str, List[int]]] = {}
    for group in GROUPS:
        arrays: Dict[str, List[int]] = {}
        for source in group.sources:
            source_path = source_dir / source.filename
            if not source_path.is_file():
                raise ShaderError("missing GLSL source: %s" % source_path)
            output = work_dir / (source.filename + ".spv")
            arrays[source.array_name] = compile_shader(
                compiler, kind, source_path, output)
        compiled[group.header] = arrays
    return compiled


def render_header(group: ShaderGroup, source_dir: Path,
                  arrays: Mapping[str, Sequence[int]]) -> str:
    lines = [
        "// Generated by tools/compile_shaders.py. DO NOT EDIT.",
        "// GLSL is the source of truth; CMake regenerates SPIR-V at build time.",
    ]
    for source in group.sources:
        digest = sha256_bytes((source_dir / source.filename).read_bytes())
        lines.append("// Source-SHA256 %s %s" % (source.filename, digest))
    for source in group.sources:
        words = arrays[source.array_name]
        lines.append("// Array-SHA256 %s %s words=%d" % (
            source.array_name, sha256_words(words), len(words)))
    lines.extend([
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace %s {" % NAMESPACE,
        "",
    ])
    for source in group.sources:
        words = arrays[source.array_name]
        lines.append("inline constexpr std::uint32_t %s[] = {" % source.array_name)
        for start in range(0, len(words), 8):
            chunk = words[start:start + 8]
            lines.append("    " + " ".join("0x%08xu," % word for word in chunk))
        lines.extend(["};", ""])
    lines.append("}  // namespace %s" % NAMESPACE)
    return "\n".join(lines) + "\n"


def _unique_matches(pattern: re.Pattern, text: str, description: str) -> Dict[str, re.Match]:
    matches: Dict[str, re.Match] = {}
    for match in pattern.finditer(text):
        name = match.group(1)
        if name in matches:
            raise ShaderError("duplicate %s entry for %s" % (description, name))
        matches[name] = match
    return matches


def parse_header(text: str) -> Tuple[Dict[str, str], Dict[str, Tuple[str, int]],
                                     Dict[str, List[int]]]:
    source_hashes = {
        match.group(1): match.group(2)
        for match in _unique_matches(SOURCE_RE, text, "source hash").values()
    }
    array_meta = {
        name: (match.group(2), int(match.group(3)))
        for name, match in _unique_matches(
            ARRAY_META_RE, text, "array hash").items()
    }
    arrays: Dict[str, List[int]] = {}
    for name, match in _unique_matches(ARRAY_RE, text, "SPIR-V array").items():
        body = match.group(2)
        words = [int(value, 16) for value in WORD_RE.findall(body)]
        if not words:
            raise ShaderError("empty SPIR-V array %s" % name)
        # Reject tokens that are not part of the generated word list.
        residue = WORD_RE.sub("", body)
        if residue.strip(" \t\r\n,"):
            raise ShaderError("malformed SPIR-V array %s" % name)
        arrays[name] = words
    return source_hashes, array_meta, arrays


def check_headers(source_dir: Path, header_dir: Path) -> List[str]:
    errors: List[str] = []
    expected_sources = manifest_sources()
    actual_sources = {
        path.name for pattern in ("*.vert", "*.frag", "*.comp")
        for path in source_dir.glob(pattern)
    }
    if actual_sources != set(expected_sources):
        missing = sorted(set(expected_sources) - actual_sources)
        extra = sorted(actual_sources - set(expected_sources))
        if missing:
            errors.append("GLSL sources missing from disk: %s" % ", ".join(missing))
        if extra:
            errors.append(
                "GLSL sources missing from shader manifest: %s" % ", ".join(extra))

    for group in GROUPS:
        header_path = header_dir / group.header
        if not header_path.is_file():
            errors.append("missing generated header: %s" % header_path)
            continue
        try:
            source_hashes, array_meta, arrays = parse_header(
                header_path.read_text(encoding="utf-8"))
        except (OSError, ShaderError) as error:
            errors.append("%s: %s" % (group.header, error))
            continue

        expected_names = {source.filename for source in group.sources}
        if set(source_hashes) != expected_names:
            errors.append(
                "%s: source list is %s, expected %s" % (
                    group.header, sorted(source_hashes), sorted(expected_names)))
        for source in group.sources:
            actual_digest = sha256_bytes((source_dir / source.filename).read_bytes())
            recorded = source_hashes.get(source.filename)
            if recorded != actual_digest:
                errors.append(
                    "%s: %s Source-SHA256 is stale; regenerate with "
                    "python3 tools/compile_shaders.py" % (group.header, source.filename))

        expected_arrays = {source.array_name for source in group.sources}
        if set(arrays) != expected_arrays or set(array_meta) != expected_arrays:
            errors.append(
                "%s: array list is %s/%s, expected %s" % (
                    group.header, sorted(arrays), sorted(array_meta),
                    sorted(expected_arrays)))
        for source in group.sources:
            words = arrays.get(source.array_name)
            meta = array_meta.get(source.array_name)
            if words is None or meta is None:
                continue
            digest, word_count = meta
            if words[0] != SPIRV_MAGIC:
                errors.append(
                    "%s: %s has invalid SPIR-V magic 0x%08x" % (
                        group.header, source.array_name, words[0]))
            if len(words) != word_count:
                errors.append(
                    "%s: %s word count is %d, expected %d" % (
                        group.header, source.array_name, len(words), word_count))
            if sha256_words(words) != digest:
                errors.append(
                    "%s: %s Array-SHA256 does not match its SPIR-V body" % (
                        group.header, source.array_name))
    return errors


def verify_compiled(source_dir: Path, header_dir: Path, compiler: Path,
                    kind: str) -> List[str]:
    """Optional strict check for an identical compiler toolchain."""
    errors: List[str] = []
    with tempfile.TemporaryDirectory(prefix="rm-shaders-") as temporary:
        try:
            compiled = compile_all(compiler, kind, source_dir, Path(temporary))
        except ShaderError as error:
            return [str(error)]
        for group in GROUPS:
            header_path = header_dir / group.header
            if not header_path.is_file():
                errors.append("missing generated header: %s" % header_path)
                continue
            try:
                _, _, arrays = parse_header(header_path.read_text(encoding="utf-8"))
            except (OSError, ShaderError) as error:
                errors.append("%s: %s" % (group.header, error))
                continue
            for source in group.sources:
                expected = compiled[group.header][source.array_name]
                actual = arrays.get(source.array_name)
                if actual != expected:
                    errors.append(
                        "%s: %s differs from %s output" % (
                            group.header, source.array_name, compiler.name))
    return errors


def write_headers(source_dir: Path, output_dir: Path, compiler: Path,
                  kind: str) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="rm-shaders-") as temporary:
        compiled = compile_all(compiler, kind, source_dir, Path(temporary))
        rendered = {
            group.header: render_header(
                group, source_dir, compiled[group.header])
            for group in GROUPS
        }
    # Validate all output before replacing any checked-in/build-tree header.
    with tempfile.TemporaryDirectory(prefix="rm-shader-check-") as temporary:
        check_dir = Path(temporary)
        for name, text in rendered.items():
            (check_dir / name).write_text(text, encoding="utf-8")
        errors = check_headers(source_dir, check_dir)
        if errors:
            raise ShaderError("internal generated-header validation failed:\n" +
                              "\n".join(errors))
    for name, text in rendered.items():
        destination = output_dir / name
        temporary = destination.with_name(destination.name + ".tmp")
        temporary.write_text(text, encoding="utf-8")
        os.replace(temporary, destination)


def parse_args(argv: Sequence[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", type=Path, default=DEFAULT_SOURCE_DIR,
                        help="directory containing GLSL sources")
    parser.add_argument("--header-dir", type=Path,
                        help="committed header directory for --check "
                             "(default: --source-dir)")
    parser.add_argument("--output-dir", type=Path,
                        help="compile and write generated headers here (CMake mode)")
    parser.add_argument("--compiler", type=Path,
                        help="glslc or glslangValidator executable")
    parser.add_argument("--compiler-kind",
                        choices=("glslc", "glslangValidator"),
                        help="compiler interface; inferred from --compiler by default")
    parser.add_argument("--check", action="store_true",
                        help="verify checked-in headers against GLSL sources")
    parser.add_argument("--verify-compiled", action="store_true",
                        help="with --check and --compiler, also compare every "
                             "SPIR-V word (requires the same toolchain)")
    return parser.parse_args(argv)


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    source_dir = args.source_dir.resolve()
    header_dir = (args.header_dir or source_dir).resolve()

    try:
        if args.check:
            errors = check_headers(source_dir, header_dir)
            if args.verify_compiled:
                if not args.compiler:
                    raise ShaderError("--verify-compiled requires --compiler")
                kind = args.compiler_kind or compiler_kind(args.compiler)
                errors.extend(verify_compiled(
                    source_dir, header_dir, args.compiler.resolve(), kind))
            if errors:
                print("Shader header check FAILED:", file=sys.stderr)
                for error in errors:
                    print(" - " + error, file=sys.stderr)
                return 1
            print("Shader header check OK: %d headers, %d GLSL sources, "
                  "source and SPIR-V hashes match." %
                  (len(GROUPS), len(manifest_sources())))
            return 0

        if args.compiler:
            compiler = args.compiler.resolve()
            kind = args.compiler_kind or compiler_kind(compiler)
        else:
            compiler, kind = find_compiler()
            if args.compiler_kind:
                kind = args.compiler_kind
        output_dir = (args.output_dir or header_dir).resolve()
        write_headers(source_dir, output_dir, compiler, kind)
        print("Generated %d SPIR-V headers from %d GLSL sources with %s (%s)." %
              (len(GROUPS), len(manifest_sources()), compiler, kind))
        return 0
    except (OSError, ShaderError) as error:
        print("Shader build FAILED: %s" % error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())