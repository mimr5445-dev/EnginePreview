#!/usr/bin/env python3
"""Reject C/C++ includes that cross the architecture's layer boundaries.

The repository is mid-migration, so a small number of exact, named edges are
recorded as transitional allowances below. Any *new* violating include fails
CI. Remove an allowance when its migration task removes the dependency.
"""
from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass
from pathlib import Path

SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"}
SCAN_ROOTS = ("app/src/main/cpp", "samples", "tests")
INCLUDE_RE = re.compile(r"^\s*#\s*include\s*([<\"])([^>\"]+)[>\"]", re.MULTILINE)
BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)
LINE_COMMENT_RE = re.compile(r"//[^\n]*")

# Exact edges that already existed when M-06 was introduced. They are visible
# and intentional; they are not a blanket exemption for either layer.
TRANSITIONAL_ALLOWANCES = {
    (
        "app/src/main/cpp/Platform/Android/native/AndroidInternal.h",
        "samples/frontline_command/android/WarGame.h",
    ),
    (
        "samples/frontline_command/android/WarGame.h",
        "Platform/Android/GameAudio.h",
    ),
    (
        "app/src/main/cpp/Engine/Render/Vulkan/VulkanRenderer.h",
        "android/native_window.h",
    ),
    (
        "app/src/main/cpp/Platform/Android/GameAudio.h",
        "samples/frontline_command/TacticsGame.h",
    ),
}

ALLOWED_TARGETS = {
    "engine": {"engine", "system"},
    "render": {"engine", "render", "system", "vulkan-api"},
    "platform": {"engine", "render", "platform", "system", "android-api", "vulkan-api"},
    "sample": {"engine", "render", "sample", "system"},
    "composition": {"engine", "render", "platform", "sample", "composition", "system",
                    "android-api", "vulkan-api", "third-party", "unknown"},
    "tests": {"engine", "render", "platform", "sample", "composition", "system",
              "android-api", "vulkan-api", "third-party", "unknown"},
}


@dataclass(frozen=True)
class Violation:
    source: str
    line: int
    include: str
    source_layer: str
    target_layer: str


@dataclass(frozen=True)
class ScanResult:
    files_scanned: int
    violations: tuple[Violation, ...]
    allowances_used: tuple[tuple[str, str], ...]


def _strip_comments(text: str) -> str:
    def preserve_lines(match: re.Match[str]) -> str:
        return "\n" * match.group(0).count("\n")

    text = BLOCK_COMMENT_RE.sub(preserve_lines, text)
    return LINE_COMMENT_RE.sub("", text)


def _is_within(path: Path, root: Path) -> bool:
    try:
        path.relative_to(root)
        return True
    except ValueError:
        return False


def _layer_for_relative(relative: str) -> str:
    relative = relative.replace("\\", "/")
    if relative == "app/src/main/cpp/main.cpp":
        return "composition"
    if relative.startswith("app/src/main/cpp/Engine/Render/Vulkan/"):
        return "render"
    if relative.startswith("app/src/main/cpp/Engine/") or relative.startswith("app/src/main/cpp/Core/"):
        return "engine"
    if relative.startswith("app/src/main/cpp/Platform/"):
        return "platform"
    if relative.startswith("app/src/main/cpp/"):
        return "composition"
    if relative.startswith("samples/"):
        return "sample"
    if relative.startswith("tests/"):
        return "tests"
    return "unknown"


def _layer_for_include(include: str, source: Path, root: Path) -> str:
    normalized = include.replace("\\", "/")
    if normalized.startswith("android/") or normalized == "android_native_app_glue.h" \
            or normalized == "jni.h":
        return "android-api"
    if normalized.startswith("vulkan/"):
        return "vulkan-api"
    if normalized.startswith("GeneratedShaders/"):
        # Build-tree SPIR-V headers generated from Engine/Render/Vulkan/Shaders.
        return "render"
    if normalized.startswith("Engine/Render/Vulkan/"):
        return "render"
    if normalized.startswith("Engine/") or normalized.startswith("Core/"):
        return "engine"
    if normalized.startswith("Platform/"):
        return "platform"
    if normalized.startswith("samples/"):
        return "sample"
    if normalized.startswith("tests/"):
        return "tests"

    candidates: list[Path] = []
    if normalized.startswith("./") or normalized.startswith("../"):
        candidates.append((source.parent / normalized).resolve())
    else:
        candidates.extend((root / normalized, root / "app/src/main/cpp" / normalized))
    for candidate in candidates:
        if candidate.is_file():
            try:
                return _layer_for_relative(candidate.relative_to(root).as_posix())
            except ValueError:
                return "third-party"
    if "/" not in normalized and not normalized.startswith("."):
        return "system"
    return "unknown"


def _iter_sources(root: Path) -> list[Path]:
    sources: list[Path] = []
    for scan_root in SCAN_ROOTS:
        base = root / scan_root
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.is_file() and path.suffix.lower() in SOURCE_SUFFIXES:
                sources.append(path)
    return sorted(sources)


def check_layers(root: Path) -> ScanResult:
    root = root.resolve()
    violations: list[Violation] = []
    allowances_used: list[tuple[str, str]] = []
    sources = _iter_sources(root)
    for source in sources:
        relative = source.relative_to(root).as_posix()
        source_layer = _layer_for_relative(relative)
        text = _strip_comments(source.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(text):
            include = match.group(2).strip()
            target_layer = _layer_for_include(include, source, root)
            if target_layer in ALLOWED_TARGETS.get(source_layer, set()):
                continue
            if (relative, include) in TRANSITIONAL_ALLOWANCES:
                allowances_used.append((relative, include))
                continue
            line = text.count("\n", 0, match.start()) + 1
            violations.append(Violation(
                relative, line, include, source_layer, target_layer))
    return ScanResult(len(sources), tuple(violations), tuple(allowances_used))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent,
                        help="repository root (defaults to this checkout)")
    args = parser.parse_args(argv)
    result = check_layers(args.root)
    if result.violations:
        print(f"Layer check failed: {len(result.violations)} violating include(s).",
              file=sys.stderr)
        for violation in result.violations:
            print(
                f"{violation.source}:{violation.line}: "
                f"{violation.source_layer} -> {violation.target_layer}: "
                f"#include \"{violation.include}\"",
                file=sys.stderr,
            )
        return 1
    print(
        f"Layer check OK: {result.files_scanned} C/C++ files, "
        f"{len(result.allowances_used)} documented transitional include(s)."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
