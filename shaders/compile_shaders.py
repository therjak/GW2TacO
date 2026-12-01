#!/usr/bin/env python3
"""Compiles GLSL shaders in shaders/ to SPIR-V and generates src/core2/vk_shaders.h."""

import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

SHADERS = [
    ("ui.vert", "kUiVertSpirv"),
    ("ui.frag", "kUiFragSpirv"),
    ("trail.vert", "kTrailVertSpirv"),
    ("trail.frag", "kTrailFragSpirv"),
]


def compile_shader(glslc: str, spirv_val: str | None, src: pathlib.Path) -> list[int]:
    with tempfile.NamedTemporaryFile(suffix=".spv") as tmp:
        subprocess.run(
            [glslc, "--target-env=vulkan1.3", "-O", str(src), "-o", tmp.name],
            check=True,
        )
        if spirv_val:
            subprocess.run(
                [spirv_val, "--target-env", "vulkan1.3", tmp.name],
                check=True,
            )
        data = pathlib.Path(tmp.name).read_bytes()
    if len(data) % 4 != 0:
        raise RuntimeError(f"SPIR-V output for {src} is not 4-byte aligned")
    return list(struct.unpack(f"<{len(data) // 4}I", data))


def format_array(name: str, words: list[int]) -> str:
    lines = [f"inline constexpr uint32_t {name}[] = {{"]
    for i in range(0, len(words), 6):
        chunk = ", ".join(f"0x{w:08x}u" for w in words[i : i + 6])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def main() -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    shaders_dir = repo_root / "shaders"
    out_header = repo_root / "src" / "core2" / "vk_shaders.h"

    glslc = shutil.which("glslc")
    if not glslc:
        print("Error: glslc not found in PATH", file=sys.stderr)
        return 1
    spirv_val = shutil.which("spirv-val")

    blocks = [
        "#pragma once",
        "// Auto-generated from shaders/*.{vert,frag} by shaders/compile_shaders.py.",
        "// Do not edit manually; run `python3 shaders/compile_shaders.py` to regenerate.",
        "",
        "#include <cstdint>",
        "",
        "namespace renderer::vk_shaders {",
        "",
    ]

    for filename, symbol in SHADERS:
        words = compile_shader(glslc, spirv_val, shaders_dir / filename)
        blocks.append(f"// Compiled from shaders/{filename} ({len(words) * 4} bytes)")
        blocks.append(format_array(symbol, words))
        blocks.append("")

    blocks.append("}  // namespace renderer::vk_shaders")
    blocks.append("")

    out_header.write_text("\n".join(blocks), encoding="utf-8")
    print(f"Generated {out_header}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
