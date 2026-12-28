"""Read selected members from local FM game-resource archives."""

import io
from pathlib import Path
import struct

import zstandard

from tools.save_tool import FOOT_HDR, HDR, RECORD, _count, _decode_footer, _read, _read_name


def _decode_blocked(frames):
    data = io.BytesIO(frames)
    decoder = zstandard.ZstdDecompressor()
    plain = bytearray()
    while data.tell() < len(frames):
        length = _count(data)
        plain.extend(decoder.decompress(_read(data, length)))
    return bytes(plain)


def _index_directory(index, prefix, names, entries):
    directory = f"{prefix}{_read_name(index)}/"
    for _ in range(_count(index)):
        base, extension = _read_name(index), _read_name(index)
        offset, length, expanded_length, _ = RECORD.unpack(_read(index, RECORD.size))
        path = directory + base + extension
        if path in names:
            if path in entries:
                raise ValueError(f"Duplicate FMF member: {path}")
            entries[path] = (offset, length, expanded_length)
    for _ in range(_count(index)):
        _index_directory(index, directory, names, entries)


def read_members(archive, names):
    """Return member bytes by full FMF path without unpacking unrelated files."""
    names = set(names)
    with Path(archive).open("rb") as stream:
        header = _read(stream, HDR)
        if header[2:6] != b"fmf." or header[-1] not in (0, 3, 4):
            raise ValueError(f"Unsupported FMF resource archive: {archive}")
        directory_offset = struct.unpack_from("<Q", header, 9)[0] + FOOT_HDR
        stream.seek(directory_offset)
        if _read(stream, FOOT_HDR)[2:6] != b"fmf.":
            raise ValueError(f"Invalid FMF resource directory: {archive}")
        member_decode = _decode_blocked if header[-1] == 3 else _decode_footer
        footer = stream.read()
        # FM24's shared.fmf prefixes directory frames with their lengths
        # while leaving member frames unprefixed.
        directory_decode = (
            _decode_blocked
            if header[-1] == 4 and footer[4:8] == b"\x28\xb5\x2f\xfd"
            else member_decode
        )
        directory = io.BytesIO(directory_decode(footer))
        entries = {}
        _index_directory(directory, "", names, entries)
        missing = names - entries.keys()
        if missing:
            raise ValueError(f"Missing FMF members: {', '.join(sorted(missing))}")

        result = {}
        for name, (offset, length, expanded_length) in entries.items():
            start = HDR + offset
            if start + length > directory_offset:
                raise ValueError(f"FMF member extends into the directory: {name}")
            stream.seek(start)
            raw = _read(stream, length)
            # Version 0 (user .fmf skins) stores members uncompressed.
            contents = raw if header[-1] == 0 else (member_decode(raw) if length else b"")
            if len(contents) != expanded_length:
                raise ValueError(f"FMF expanded size differs from the directory: {name}")
            result[name] = contents
        return result
