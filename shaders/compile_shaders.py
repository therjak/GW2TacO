#!/usr/bin/env python3
"""Compiles shaders in shaders/ to SPIR-V (vk_shaders.h) and DXBC (dx11_shaders.h)."""

import argparse
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

VK_SHADERS = [
    ("ui.vert", "kUiVertSpirv"),
    ("ui.frag", "kUiFragSpirv"),
    ("trail.vert", "kTrailVertSpirv"),
    ("trail.frag", "kTrailFragSpirv"),
]

DX11_SHADERS = [
    ("trail.hlsl", "vs_4_0", "vsmain", "kTrailVertDxbc"),
    ("trail.hlsl", "ps_4_0", "psmain", "kTrailFragDxbc"),
]


def compile_spirv(glslc: str, spirv_val: str | None, src: pathlib.Path) -> list[int]:
    with tempfile.NamedTemporaryFile(suffix=".spv", delete=False) as tmp:
        tmp_path = pathlib.Path(tmp.name)
    try:
        subprocess.run(
            [glslc, "--target-env=vulkan1.3", "-O", str(src), "-o", str(tmp_path)],
            check=True,
        )
        if spirv_val:
            subprocess.run(
                [spirv_val, "--target-env", "vulkan1.3", str(tmp_path)],
                check=True,
            )
        data = tmp_path.read_bytes()
    finally:
        tmp_path.unlink(missing_ok=True)
    if len(data) % 4 != 0:
        raise RuntimeError(f"SPIR-V output for {src} is not 4-byte aligned")
    return list(struct.unpack(f"<{len(data) // 4}I", data))


def format_u32_array(name: str, words: list[int]) -> str:
    lines = [f"inline constexpr uint32_t {name}[] = {{"]
    for i in range(0, len(words), 6):
        chunk = ", ".join(f"0x{w:08x}u" for w in words[i : i + 6])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def find_fxc() -> str | None:
    fxc = shutil.which("fxc")
    if fxc:
        return fxc
    kits_root = pathlib.Path(
        os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
    ) / "Windows Kits" / "10" / "bin"
    if kits_root.is_dir():
        candidates = sorted(kits_root.glob("*/x64/fxc.exe"), reverse=True)
        if candidates:
            return str(candidates[0])
    return None


def compile_dxbc(fxc: str, src: pathlib.Path, profile: str, entry: str) -> bytes:
    with tempfile.NamedTemporaryFile(suffix=".dxbc", delete=False) as tmp:
        tmp_path = pathlib.Path(tmp.name)
    try:
        subprocess.run(
            [fxc, "/nologo", "/T", profile, "/E", entry, "/Fo", str(tmp_path), str(src)],
            check=True,
        )
        return tmp_path.read_bytes()
    finally:
        tmp_path.unlink(missing_ok=True)


def format_u8_array(name: str, data: bytes) -> str:
    lines = [f"inline constexpr uint8_t {name}[] = {{"]
    for i in range(0, len(data), 12):
        chunk = ", ".join(f"{b:3d}" for b in data[i : i + 12])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def generate_vk(repo_root: pathlib.Path, glslc: str) -> None:
    shaders_dir = repo_root / "shaders"
    out_header = repo_root / "src" / "core2" / "vk_shaders.h"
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

    for filename, symbol in VK_SHADERS:
        words = compile_spirv(glslc, spirv_val, shaders_dir / filename)
        blocks.append(f"// Compiled from shaders/{filename} ({len(words) * 4} bytes)")
        blocks.append(format_u32_array(symbol, words))
        blocks.append("")

    blocks.append("}  // namespace renderer::vk_shaders")
    blocks.append("")

    out_header.write_text("\n".join(blocks), encoding="utf-8")
    print(f"Generated {out_header}")


def generate_dx11(repo_root: pathlib.Path, fxc: str) -> None:
    shaders_dir = repo_root / "shaders"
    out_header = repo_root / "src" / "core2" / "dx11_shaders.h"

    blocks = [
        "#pragma once",
        "// Auto-generated from shaders/trail.hlsl by shaders/compile_shaders.py.",
        "// Do not edit manually; run `python3 shaders/compile_shaders.py --dx11` to regenerate.",
        "",
        "#include <cstdint>",
        "",
        "namespace renderer::dx11_shaders {",
        "",
    ]

    for filename, profile, entry, symbol in DX11_SHADERS:
        data = compile_dxbc(fxc, shaders_dir / filename, profile, entry)
        blocks.append(
            f"// Compiled from shaders/{filename} ({entry}, {profile}, {len(data)} bytes)"
        )
        blocks.append(format_u8_array(symbol, data))
        blocks.append("")

    blocks.append("}  // namespace renderer::dx11_shaders")
    blocks.append("")

    out_header.write_text("\n".join(blocks), encoding="utf-8")
    print(f"Generated {out_header}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vk", action="store_true", help="Compile Vulkan SPIR-V shaders")
    parser.add_argument("--dx11", action="store_true", help="Compile DX11 DXBC shaders")
    args = parser.parse_args()

    repo_root = pathlib.Path(__file__).resolve().parent.parent
    want_vk = args.vk or not args.dx11
    want_dx11 = args.dx11 or not args.vk

    glslc = shutil.which("glslc") if want_vk else None
    fxc = find_fxc() if want_dx11 else None

    if args.vk and not glslc:
        print("Error: glslc not found in PATH", file=sys.stderr)
        return 1
    if args.dx11 and not fxc:
        print("Error: fxc.exe not found in PATH or Windows Kits", file=sys.stderr)
        return 1
    if not glslc and not fxc:
        print("Error: neither glslc nor fxc.exe found", file=sys.stderr)
        return 1

    if glslc:
        generate_vk(repo_root, glslc)
    if fxc:
        generate_dx11(repo_root, fxc)
    return 0


if __name__ == "__main__":
    sys.exit(main())
