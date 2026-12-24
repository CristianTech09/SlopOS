#!/usr/bin/env python3
"""Create the tiny SlopOS filesystem image consumed by the boot kernel."""

import pathlib
import struct
import sys

SECTOR_SIZE = 512
MAX_FS_SECTORS = 832
DIRECTORY_SECTORS = 8
DATA_START = 2 + DIRECTORY_SECTORS
ENTRY = struct.Struct("<64sIIB")


def build_fs(output_path: pathlib.Path, files: list[tuple[str, pathlib.Path]],
             directories: list[str]) -> None:
    entries: list[tuple[str, bytes, int]] = []
    for path in directories:
        entries.append((validate_path(path), b"", 1))
    for path, host_path in files:
        data = host_path.read_bytes()
        if not data:
            raise ValueError(f"{path} binary is empty")
        entries.append((validate_path(path), data, 0))

    paths = [path for path, _, _ in entries]
    if len(set(paths)) != len(paths):
        raise ValueError("duplicate filesystem path")
    kinds = {path: kind for path, _, kind in entries}
    for path, _, _ in entries:
        parent = parent_path(path)
        if parent != "/" and kinds.get(parent) != 1:
            raise ValueError(f"parent directory missing for {path}")

    data_sector = DATA_START
    packed_entries = []
    payloads = []
    for path, data, kind in entries:
        if kind:
            first_sector = size = 0
        else:
            first_sector = data_sector
            size = len(data)
            sectors = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
            data_sector += sectors
            payloads.append(data + bytes(sectors * SECTOR_SIZE - size))
        packed_entries.append(ENTRY.pack(path.encode("ascii"), first_sector, size, kind))

    total_sectors = data_sector
    if len(packed_entries) > DIRECTORY_SECTORS * SECTOR_SIZE // ENTRY.size:
        raise ValueError("directory has too many entries for its eight-sector table")
    if total_sectors > MAX_FS_SECTORS:
        raise ValueError(f"filesystem needs {total_sectors} sectors; maximum is {MAX_FS_SECTORS}")

    header = b"SLOP" + bytes(SECTOR_SIZE - 4)
    directory = b"".join(packed_entries).ljust(DIRECTORY_SECTORS * SECTOR_SIZE, b"\0")
    image = header + bytes(SECTOR_SIZE) + directory + b"".join(payloads)
    output_path.write_bytes(image)
    print(f"Filesystem image: {output_path} ({len(image)} bytes, {total_sectors} sectors)")


def validate_path(path: str) -> str:
    if not path.startswith("/") or path == "/" or len(path.encode("ascii")) > 63:
        raise ValueError(f"invalid filesystem path: {path}")
    components = path[1:].split("/")
    if any(not part or part in (".", "..") for part in components):
        raise ValueError(f"invalid filesystem path: {path}")
    return path


def parent_path(path: str) -> str:
    parent = path.rsplit("/", 1)[0]
    return parent or "/"


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("Usage: create_fs.py <fs.img> [--dir /path] [--file /path=host-file]")
    try:
        output = pathlib.Path(sys.argv[1])
        files: list[tuple[str, pathlib.Path]] = []
        directories: list[str] = []
        args = iter(sys.argv[2:])
        for flag in args:
            value = next(args, "")
            if flag == "--dir":
                directories.append(value)
            elif flag == "--file" and "=" in value:
                path, host_path = value.split("=", 1)
                files.append((path, pathlib.Path(host_path)))
            else:
                raise ValueError(f"invalid argument: {flag} {value}")
        build_fs(output, files, directories)
    except (OSError, ValueError) as exc:
        raise SystemExit(f"create_fs.py: {exc}")
