"""Read primitives for the local FMF panel index."""
import struct
import zstandard as zstd

HDR = 26
FOOT_HDR = 9
MAGIC = b"\x02\x01fmf.\x08\x00\x00"
U32 = struct.Struct("<I")
RECORD = struct.Struct("<QQQ16s")


def _read(stream, size):
    data = stream.read(size)
    if len(data) != size:
        raise ValueError("footer 目录截断")
    return data


def _count(stream):
    return U32.unpack(_read(stream, U32.size))[0]


def _read_name(stream):
    return _read(stream, _count(stream)).decode("utf-8", "surrogateescape")


def _decode_footer(frames):
    # footer 可由多个连续的 zstd 帧组成。
    pieces = []
    while frames:
        decoder = zstd.ZstdDecompressor().decompressobj()
        pieces.append(decoder.decompress(frames))
        if not decoder.eof:
            raise ValueError("footer 压缩帧截断")
        frames = decoder.unused_data
    return b"".join(pieces)


