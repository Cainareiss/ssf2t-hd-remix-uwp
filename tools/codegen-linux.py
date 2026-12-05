#!/usr/bin/env python3
"""Generate the pinned SSF2T guest image on Linux without PowerShell."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import sys
from urllib.request import Request, urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent.parent
SDK_VERSION = "0.10.0"
SDK_SHA256 = "0388edb3f8fb1444f1b0ad5d440cb02d9690ac20a76b04fd6b7dcc19f59328a6"
XEX_SHA256 = "6e1c2f9ed7d1102a311a5f5626563527eda5f85b2fbe8db8405b866ded3f31ee"
XEXP_SHA256 = "a2e8e66b482c5d3a0d3a5d3f67a3cecb7a12ce1f6189196694fd3e765910606c"
PREFIX_RULES = (
    r"(?<![A-Za-z0-9])sub_[0-9A-F]{8}\b",
    r"(?<![A-Za-z0-9_])(?:xstart|PPCImageConfig|PPCFuncMappings|ssf2t_hd_remix_RegisterFunctions|__(?:save|rest)(?:gprlr|fpr|vmx)_[0-9]+)\b",
)
VARIANTS = {
    "base": ("base013_", "0.0.1.3", None),
    "tu": ("tu023_", "0.0.2.3", XEXP_SHA256),
}
REQUIRED_FILES = {
    "sources.cmake",
    "ssf2t_hd_remix_pch.h",
    "ssf2t_hd_remix_init.h",
    "ssf2t_hd_remix_funcs.h",
    "ssf2t_hd_remix_init.cpp",
    "ssf2t_hd_remix_register.cpp",
}


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def sha256_text(path: Path) -> str:
    text = path.read_text(encoding="utf-8").replace("\r", "")
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def sdk_executable() -> Path:
    sdk_root = ROOT / "tools" / "rexglue"
    executable = sdk_root / "linux-amd64" / "bin" / "rexglue"
    if executable.exists():
        return executable

    sdk_root.mkdir(parents=True, exist_ok=True)
    archive = sdk_root / f"rexglue-sdk-{SDK_VERSION}-linux-amd64.zip"
    if not archive.exists() or sha256_file(archive) != SDK_SHA256:
        url = (
            "https://github.com/rexglue/rexglue-sdk/releases/download/"
            f"v{SDK_VERSION}/rexglue-sdk-{SDK_VERSION}-linux-amd64.zip"
        )
        temporary = archive.with_suffix(".download")
        print(f"Downloading ReXGlue SDK {SDK_VERSION}…", flush=True)
        request = Request(url, headers={"User-Agent": "ssf2t-hd-remix-recompiled"})
        digest = hashlib.sha256()
        try:
            with urlopen(request, timeout=60) as response, temporary.open("wb") as output:
                for chunk in iter(lambda: response.read(1024 * 1024), b""):
                    output.write(chunk)
                    digest.update(chunk)
            if digest.hexdigest() != SDK_SHA256:
                raise RuntimeError("The ReXGlue SDK checksum does not match the pinned release.")
            temporary.replace(archive)
        finally:
            temporary.unlink(missing_ok=True)

    with ZipFile(archive) as package:
        for item in package.infolist():
            relative = Path(item.filename)
            destination = (sdk_root / relative).resolve()
            if destination != sdk_root.resolve() and sdk_root.resolve() not in destination.parents:
                raise RuntimeError(f"Unsafe path in SDK archive: {item.filename}")
        package.extractall(sdk_root)

    if not executable.is_file():
        raise RuntimeError("The SDK archive does not contain linux-amd64/bin/rexglue.")
    executable.chmod(executable.stat().st_mode | 0o111)
    return executable


def manifest_text(name: str) -> str:
    config = ROOT / "config" / "guest" / name
    template = config / "manifest.template.toml"
    return template.read_text(encoding="utf-8").replace("@ROOT@", ROOT.as_posix())


def guest_stamp(name: str) -> str:
    prefix, _, xexp_hash = VARIANTS[name]
    config = ROOT / "config" / "guest" / name
    fields = (
        f"sdk={SDK_VERSION}",
        f"prefix={prefix}",
        f"xex={XEX_SHA256}",
        f"xexp={xexp_hash or 'none'}",
        f"manifest={sha256_text(config / 'manifest.template.toml')}",
        f"overrides={sha256_text(config / 'overrides.toml')}",
        f"discovered={sha256_text(config / 'discovered-functions.toml')}",
        f"prefix-rules={hashlib.sha256('\n'.join(PREFIX_RULES).encode()).hexdigest()}",
    )
    return "\n".join(fields) + "\n"


def required_outputs(directory: Path) -> set[str]:
    required = set(REQUIRED_FILES)
    source_list = directory / "sources.cmake"
    if source_list.exists():
        for source in re.findall(r"[A-Za-z0-9_.]+\.cpp", source_list.read_text(encoding="utf-8")):
            required.add(source)
            match = re.match(r"^(.+)_recomp\.(\d+)\.cpp$", source)
            if match:
                required.add(f"{match[1]}_funcs.{match[2]}.h")
    return required


def image_is_current(name: str) -> bool:
    output = ROOT / "generated" / name
    stamp = output / "ssf2t-guest.stamp"
    return (
        (output / "sources.cmake").is_file()
        and stamp.is_file()
        and stamp.read_text(encoding="utf-8").replace("\r", "") == guest_stamp(name)
        and all((output / item).is_file() for item in required_outputs(output))
    )


def validate_inputs(name: str) -> tuple[Path, Path | None]:
    game_folder = ROOT / "game" / "extracted"
    xex = game_folder / "default.xex"
    if not xex.is_file() or sha256_file(xex) != XEX_SHA256:
        raise RuntimeError(
            "game/extracted/default.xex is missing or is not the supported XBLA version 0.0.1.3."
        )
    xexp = game_folder / "default.xexp"
    if VARIANTS[name][2] is not None:
        if not xexp.is_file() or sha256_file(xexp) != XEXP_SHA256:
            raise RuntimeError(
                "The Title Update image needs the supported default.xexp in game/extracted."
            )
        return xex, xexp
    return xex, None


def generate(name: str, executable: Path, force: bool) -> None:
    xex, xexp = validate_inputs(name)
    output = ROOT / "generated" / name
    if not force and image_is_current(name):
        print(f"generated/{name}: current")
        return

    paths = ROOT / "out" / "codegen" / name
    input_dir = paths / "input"
    raw_dir = paths / "raw"
    input_dir.mkdir(parents=True, exist_ok=True)
    raw_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(xex, input_dir / "default.xex")
    if xexp:
        shutil.copy2(xexp, input_dir / "default.xexp")
    else:
        (input_dir / "default.xexp").unlink(missing_ok=True)

    manifest = paths / "manifest.toml"
    manifest.write_text(manifest_text(name), encoding="utf-8")
    log_path = paths / "codegen.log"
    command = [str(executable), "--log-level", "info", "codegen"]
    if force:
        command.append("--ignore-stamp")
    command.append(str(manifest))
    print(f"Generating the {name} guest image with ReXGlue {SDK_VERSION}…", flush=True)
    with log_path.open("w", encoding="utf-8") as log:
        result = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT)
    print(log_path.read_text(encoding="utf-8", errors="replace"), end="")
    if result.returncode:
        raise RuntimeError(f"ReXGlue code generation failed with exit code {result.returncode}.")

    staging = output.with_name(output.name + ".new")
    previous = output.with_name(output.name + ".old")
    shutil.rmtree(staging, ignore_errors=True)
    shutil.rmtree(previous, ignore_errors=True)
    staging.mkdir(parents=True)
    try:
        for source in raw_dir.iterdir():
            if not source.is_file() or source.suffix not in {".h", ".cpp", ".cmake"}:
                continue
            target = staging / source.name
            if source.suffix == ".cmake":
                shutil.copy2(source, target)
                continue
            text = source.read_text(encoding="utf-8")
            for pattern in PREFIX_RULES:
                text = re.sub(pattern, lambda match: VARIANTS[name][0] + match.group(), text)
            if re.search(r"^DEFINE_REX_FUNC\((?!" + re.escape(VARIANTS[name][0]) + ")", text, re.M):
                raise RuntimeError(f"An unprefixed guest function remains in {source.name}.")
            target.write_text(text, encoding="utf-8", newline="")

        missing = sorted(item for item in required_outputs(staging) if not (staging / item).is_file())
        if missing:
            raise RuntimeError(f"Generated image is missing {missing[0]} and {len(missing) - 1} other files.")
        (staging / "ssf2t-guest.stamp").write_text(guest_stamp(name), encoding="utf-8")
        if output.exists():
            output.rename(previous)
        try:
            staging.rename(output)
        except OSError:
            if previous.exists():
                previous.rename(output)
            raise
        shutil.rmtree(previous, ignore_errors=True)
    except Exception:
        shutil.rmtree(staging, ignore_errors=True)
        raise

    count = sum(1 for item in output.iterdir() if item.is_file())
    size_mb = sum(item.stat().st_size for item in output.iterdir() if item.is_file()) // 1_000_000
    print(f"generated/{name}: wrote {count} files ({size_mb} MB); required-file check passed.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--title-update", action="store_true", help="generate the optional 0.0.2.3 image")
    parser.add_argument("--force", action="store_true", help="regenerate even when the image is current")
    parser.add_argument("--check", action="store_true", help="check the image stamp and required generated files")
    args = parser.parse_args()
    variants = ["base"] + (["tu"] if args.title_update else [])
    try:
        if args.check:
            stale = [name for name in variants if not image_is_current(name)]
            for name in variants:
                print(f"generated/{name}: {'out of date or missing' if name in stale else 'current'}")
            return 1 if stale else 0
        executable = sdk_executable()
        version = subprocess.run(
            [str(executable), "--version"], check=True, capture_output=True, text=True
        ).stdout.strip()
        if version != SDK_VERSION:
            raise RuntimeError(f"Found ReXGlue {version}; expected {SDK_VERSION}.")
        for name in variants:
            generate(name, executable, args.force)
    except (OSError, RuntimeError, ValueError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
