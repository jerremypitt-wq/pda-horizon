"""Framed USB service protocol shared by Horizon, Hermes and Horizon Service Tool.

This module is the host-side reference implementation. It deliberately has no
serial-port dependency: transport ownership belongs to the desktop application.
"""
from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
import json
import struct
import zlib
from typing import Iterable


MAGIC = b"HST1"
PROTOCOL_VERSION = 1
MAX_PAYLOAD = 4096

# magic, version, kind, command, sequence, payload_length
_HEADER = struct.Struct("<4sBBHII")
_CRC = struct.Struct("<I")
FRAME_OVERHEAD = _HEADER.size + _CRC.size


class FrameKind(IntEnum):
    REQUEST = 1
    RESPONSE = 2
    EVENT = 3


class Command(IntEnum):
    HELLO = 0x0001
    GET_INFO = 0x0002
    GET_DIAGNOSTICS = 0x0003
    GET_PARTITIONS = 0x0004
    GET_LOG = 0x0005
    REBOOT = 0x0006

    PREPARE_UPDATE = 0x0010
    OTA_BEGIN = 0x0011
    OTA_DATA = 0x0012
    OTA_FINISH = 0x0013
    ROLLBACK = 0x0014

    BACKUP_BEGIN = 0x0020
    BACKUP_DATA = 0x0021
    BACKUP_FINISH = 0x0022


@dataclass(frozen=True)
class Frame:
    """One validated protocol frame."""

    kind: FrameKind
    command: int
    sequence: int
    payload: bytes = b""
    version: int = PROTOCOL_VERSION


def encode_frame(frame: Frame, *, max_payload: int = MAX_PAYLOAD) -> bytes:
    """Serialize a frame with a CRC-32 over header and payload."""
    try:
        kind = FrameKind(frame.kind)
    except (TypeError, ValueError) as exc:
        raise ValueError(f"unsupported frame kind: {frame.kind!r}") from exc

    if not 0 <= int(frame.version) <= 0xFF:
        raise ValueError("protocol version must fit in uint8")
    if not 0 <= int(frame.command) <= 0xFFFF:
        raise ValueError("command must fit in uint16")
    if not 0 <= int(frame.sequence) <= 0xFFFFFFFF:
        raise ValueError("sequence must fit in uint32")
    if not isinstance(frame.payload, (bytes, bytearray, memoryview)):
        raise TypeError("payload must be bytes-like")

    payload = bytes(frame.payload)
    if len(payload) > max_payload:
        raise ValueError(f"payload is too large: {len(payload)} > {max_payload}")

    header = _HEADER.pack(
        MAGIC, int(frame.version), int(kind), int(frame.command),
        int(frame.sequence), len(payload),
    )
    body = header + payload
    checksum = zlib.crc32(body) & 0xFFFFFFFF
    return body + _CRC.pack(checksum)


def encode_json(value: object) -> bytes:
    """Encode a small control payload as deterministic UTF-8 JSON."""
    return json.dumps(
        value, ensure_ascii=False, separators=(",", ":"), sort_keys=True,
    ).encode("utf-8")


def decode_json(payload: bytes):
    """Decode a UTF-8 JSON control payload, raising ValueError on bad input."""
    try:
        return json.loads(payload.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ValueError(f"invalid UTF-8 JSON payload: {exc}") from exc


class FrameParser:
    """Incremental parser for partial, concatenated and noisy serial reads.

    Invalid headers and CRC failures are discarded one byte at a time so the
    parser can resynchronize at the next HST1 magic sequence. The advertised
    payload length is checked before waiting for or allocating the full frame.
    """

    def __init__(
        self,
        *,
        max_payload: int = MAX_PAYLOAD,
        accepted_version: int = PROTOCOL_VERSION,
    ) -> None:
        if max_payload < 0:
            raise ValueError("max_payload must be non-negative")
        if not 0 <= accepted_version <= 0xFF:
            raise ValueError("accepted_version must fit in uint8")
        self.max_payload = max_payload
        self.accepted_version = accepted_version
        self._buffer = bytearray()
        self.discarded_bytes = 0
        self.invalid_headers = 0
        self.crc_errors = 0

    @property
    def buffered_bytes(self) -> int:
        return len(self._buffer)

    def reset(self) -> None:
        self._buffer.clear()
        self.discarded_bytes = 0
        self.invalid_headers = 0
        self.crc_errors = 0

    def feed(self, data: bytes | bytearray | memoryview) -> list[Frame]:
        if not isinstance(data, (bytes, bytearray, memoryview)):
            raise TypeError("serial input must be bytes-like")
        if data:
            self._buffer.extend(data)

        result: list[Frame] = []
        while True:
            start = self._buffer.find(MAGIC)
            if start < 0:
                # Keep enough trailing bytes for a magic sequence split
                # across the next serial read.
                keep = min(len(self._buffer), len(MAGIC) - 1)
                drop = len(self._buffer) - keep
                if drop:
                    del self._buffer[:drop]
                    self.discarded_bytes += drop
                break

            if start:
                del self._buffer[:start]
                self.discarded_bytes += start

            if len(self._buffer) < _HEADER.size:
                break

            magic, version, kind_raw, command, sequence, payload_len = (
                _HEADER.unpack_from(self._buffer)
            )
            if (
                magic != MAGIC
                or version != self.accepted_version
                or kind_raw not in FrameKind._value2member_map_
                or payload_len > self.max_payload
            ):
                del self._buffer[0]
                self.discarded_bytes += 1
                self.invalid_headers += 1
                continue

            frame_len = _HEADER.size + payload_len + _CRC.size
            if len(self._buffer) < frame_len:
                break

            expected_crc = _CRC.unpack_from(
                self._buffer, _HEADER.size + payload_len,
            )[0]
            actual_crc = zlib.crc32(
                memoryview(self._buffer)[:_HEADER.size + payload_len]
            ) & 0xFFFFFFFF
            if actual_crc != expected_crc:
                del self._buffer[0]
                self.discarded_bytes += 1
                self.crc_errors += 1
                continue

            payload = bytes(self._buffer[_HEADER.size:_HEADER.size + payload_len])
            result.append(Frame(
                kind=FrameKind(kind_raw),
                command=command,
                sequence=sequence,
                payload=payload,
                version=version,
            ))
            del self._buffer[:frame_len]

        return result


def iter_encoded(frames: Iterable[Frame]) -> Iterable[bytes]:
    """Encode a sequence of frames without concatenating the transport stream."""
    for frame in frames:
        yield encode_frame(frame)
