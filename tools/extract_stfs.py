#!/usr/bin/env python3
"""Extract the supported SSF2T XBLA or Title Update package on Linux."""
from __future__ import annotations

import argparse
import mmap
from pathlib import Path, PurePosixPath
import shutil
import struct
import sys
import tempfile
from zipfile import BadZipFile, ZipFile

TITLE_ID = 0x584108A4
GAME_CONTENT = 0x000D0000
UPDATE_CONTENT = 0x000B0000
BLOCK_SIZE = 0x1000
BLOCK_LEVELS = (0xAA, 0x70E4, 0x4AF768)
MAGIC = (b"LIVE", b"PIRS", b"CON ")


class StfsPackage:
    def __init__(self, path: Path):
        self.path = path
        self.file = path.open("rb")
        self.data = mmap.mmap(self.file.fileno(), 0, access=mmap.ACCESS_READ)
        if len(self.data) < 0x381 or self.data[:4] not in MAGIC:
            raise ValueError("The input is not an Xbox 360 STFS package.")
        if self.be32(0x360) != TITLE_ID:
            raise ValueError(f"Unexpected title ID 0x{self.be32(0x360):08X}.")
        self.content_type = self.be32(0x344)
        if self.content_type not in (GAME_CONTENT, UPDATE_CONTENT):
            raise ValueError(f"Unsupported package content type 0x{self.content_type:08X}.")
        self.base = (self.be32(0x340) + BLOCK_SIZE - 1) & ~(BLOCK_SIZE - 1)
        self.shift = 0 if self.data[0x37B] & 1 else 1
        self.file_table_blocks = self.le16(0x37C)
        self.file_table_start = self.le24(0x37E)

    def close(self) -> None:
        self.data.close()
        self.file.close()

    def range(self, offset: int, size: int) -> None:
        if offset < 0 or size < 0 or offset + size > len(self.data):
            raise ValueError("The package contains an invalid block reference.")

    def be32(self, offset: int) -> int:
        self.range(offset, 4)
        return struct.unpack_from(">I", self.data, offset)[0]

    def le16(self, offset: int) -> int:
        self.range(offset, 2)
        return int.from_bytes(self.data[offset : offset + 2], "little")

    def le24(self, offset: int) -> int:
        self.range(offset, 3)
        return int.from_bytes(self.data[offset : offset + 3], "little")

    def block_offset(self, block: int) -> int:
        if block < 0:
            raise ValueError("The package contains a negative block reference.")
        adjusted = block
        for level in BLOCK_LEVELS:
            adjusted += ((block + level) // level) << self.shift
            if block < level:
                break
        offset = self.base + (adjusted << 12)
        self.range(offset, BLOCK_SIZE)
        return offset

    def next_block(self, block: int) -> int:
        if block < 0:
            raise ValueError("The package contains an invalid block chain.")
        step = 0xAB if self.shift == 0 else 0xAC
        if block < 0xAA:
            hash_block = 0
        else:
            hash_block = (block // 0xAA) * step + ((block // 0x70E4) + 1 << self.shift)
            if block // 0x70E4:
                hash_block += 1 << self.shift
        offset = self.base + (hash_block << 12) + (block % 0xAA) * 0x18 + 0x15
        self.range(offset, 3)
        return int.from_bytes(self.data[offset : offset + 3], "big")

    def entries(self) -> list[tuple[str, bool, int, int, int]]:
        if not self.file_table_blocks or self.file_table_blocks > 1024:
            raise ValueError("The package has an invalid file table.")
        entries: list[int] = []
        block = self.file_table_start
        visited: set[int] = set()
        for _ in range(self.file_table_blocks):
            if block in visited:
                raise ValueError("The package file table contains a cycle.")
            visited.add(block)
            offset = self.block_offset(block)
            entries.extend(offset + index * 0x40 for index in range(0x40))
            block = self.next_block(block)

        names: list[str | None] = []
        parents: list[int] = []
        metadata: list[tuple[bool, int, int, int] | None] = []
        for entry in entries:
            self.range(entry, 0x38)
            length = self.data[entry + 0x28] & 0x3F
            if not length:
                names.append(None)
                parents.append(-1)
                metadata.append(None)
                continue
            name = self.data[entry : entry + length].decode("ascii")
            if name in ("", ".", "..") or "/" in name or "\\" in name or "\0" in name:
                raise ValueError("The package contains an unsafe path.")
            flags = self.data[entry + 0x28]
            names.append(name)
            parents.append(int.from_bytes(self.data[entry + 0x32 : entry + 0x34], "big"))
            metadata.append(
                (
                    bool(flags & 0x80),
                    bool(flags & 0x40),
                    self.le24(entry + 0x2F),
                    self.be32(entry + 0x34),
                )
            )

        paths: dict[int, str] = {}
        resolving: set[int] = set()

        def resolve(index: int) -> str:
            if index in paths:
                return paths[index]
            if index < 0 or index >= len(names) or names[index] is None or index in resolving:
                raise ValueError("The package contains an invalid directory reference.")
            resolving.add(index)
            parent = parents[index]
            if parent == 0xFFFF:
                path = names[index]
            else:
                path = resolve(parent) + "/" + names[index]
            resolving.remove(index)
            PurePosixPath(path)
            paths[index] = path
            return path

        result = []
        for index, name in enumerate(names):
            if name is None:
                continue
            is_directory, contiguous, start, size = metadata[index]
            result.append((resolve(index), is_directory, contiguous, start, size))
        if self.content_type == UPDATE_CONTENT:
            result = [item for item in result if item[0] == "default.xexp" and not item[1]]
            if not result:
                raise ValueError("The Title Update package has no root-level default.xexp.")
        return result

    def extract(self, destination: Path) -> int:
        entries = self.entries()
        count = 0
        for relative, is_directory, contiguous, start, size in entries:
            output = destination.joinpath(*PurePosixPath(relative).parts)
            if is_directory:
                output.mkdir(parents=True, exist_ok=True)
                continue
            output.parent.mkdir(parents=True, exist_ok=True)
            remaining = size
            block = start
            visited: set[int] = set()
            with output.open("xb") as target:
                while remaining:
                    if block in visited:
                        raise ValueError(f"File block chain loops while extracting {relative}.")
                    visited.add(block)
                    offset = self.block_offset(block)
                    amount = min(BLOCK_SIZE, remaining)
                    target.write(self.data[offset : offset + amount])
                    remaining -= amount
                    if remaining:
                        block = block + 1 if contiguous else self.next_block(block)
            count += 1
        return count


def package_path(source: Path, temporary: Path) -> Path:
    if source.suffix.lower() != ".zip":
        return source
    try:
        with ZipFile(source) as archive:
            candidates = []
            for item in archive.infolist():
                if item.is_dir() or item.file_size < 4:
                    continue
                with archive.open(item) as stream:
                    if stream.read(4) in MAGIC:
                        candidates.append(item)
            if len(candidates) != 1:
                raise ValueError("ZIP must contain exactly one Xbox 360 STFS package.")
            target = temporary / "package.stfs"
            with archive.open(candidates[0]) as stream, target.open("xb") as output:
                shutil.copyfileobj(stream, output, length=1024 * 1024)
            return target
    except BadZipFile as error:
        raise ValueError("The ZIP file is damaged.") from error


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path, help="STFS package, or ZIP containing one STFS package")
    parser.add_argument("output", type=Path, help="new or empty output folder")
    args = parser.parse_args()
    source = args.package.expanduser().resolve()
    output = args.output.expanduser().resolve()
    if not source.is_file():
        parser.error(f"package does not exist: {source}")
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        parser.error(f"output folder must be new or empty: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="ssf2t-stfs-") as temporary:
            input_package = package_path(source, Path(temporary))
            staging = Path(tempfile.mkdtemp(prefix=output.name + ".new-", dir=output.parent))
            try:
                package = StfsPackage(input_package)
                try:
                    count = package.extract(staging)
                    kind = "game" if package.content_type == GAME_CONTENT else "Title Update"
                finally:
                    package.close()
                if output.exists():
                    output.rmdir()
                staging.rename(output)
            except Exception:
                shutil.rmtree(staging, ignore_errors=True)
                raise
        print(f"Extracted {count} file(s) from the SSF2T {kind} package to {output}")
    except (OSError, ValueError, UnicodeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
