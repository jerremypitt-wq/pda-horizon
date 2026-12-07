"""Synchronous host-side client for the Horizon Service Tool USB protocol.

The serial transport is injected by the caller. This keeps the protocol layer
testable and allows the desktop GUI to own port discovery and lifecycle.
"""
from __future__ import annotations

from collections import deque
import threading
import time
from typing import Any

try:  # package import (python -m tools.service_tool...) or test discovery
    from .protocol import (
        Command, Frame, FrameKind, FrameParser, PROTOCOL_VERSION,
        decode_json, encode_frame, encode_json,
    )
except ImportError:  # direct script / unittest discover -s tools/service_tool/tests
    from protocol import (
        Command, Frame, FrameKind, FrameParser, PROTOCOL_VERSION,
        decode_json, encode_frame, encode_json,
    )


class ServiceError(RuntimeError):
    """Base error for communication with the device service."""


class ServiceTimeout(ServiceError):
    """No matching response arrived before the request deadline."""


class ProtocolError(ServiceError):
    """The device returned a response that violates the request contract."""


class ServiceClient:
    """One outstanding request at a time over a serial-like byte transport.

    The transport must provide read(size), write(data), and may provide
    in_waiting, timeout, flush and is_open attributes (as pySerial does).
    Configure a finite transport timeout; this client temporarily tightens it
    to the remaining request deadline and restores the original value.
    """

    def __init__(self, transport: Any, *, max_payload: int = 4096) -> None:
        if transport is None or not callable(getattr(transport, "read", None)) \
                or not callable(getattr(transport, "write", None)):
            raise TypeError("transport must provide read(size) and write(data)")
        self.transport = transport
        self.parser = FrameParser(max_payload=max_payload)
        self._sequence = 0
        self._lock = threading.Lock()
        self.events: deque[Frame] = deque(maxlen=128)
        self.unmatched: deque[Frame] = deque(maxlen=128)

    def _next_sequence(self) -> int:
        self._sequence = (self._sequence + 1) & 0xFFFFFFFF
        if self._sequence == 0:
            self._sequence = 1
        return self._sequence

    def _read_some(self) -> bytes:
        waiting = int(getattr(self.transport, "in_waiting", 0) or 0)
        size = max(1, min(512, waiting if waiting else 1))
        data = self.transport.read(size)
        if data is None:
            return b""
        if not isinstance(data, (bytes, bytearray, memoryview)):
            raise ProtocolError("serial transport returned non-bytes data")
        return bytes(data)

    def request(
        self,
        command: int | Command,
        payload: bytes = b"",
        *,
        timeout: float = 2.0,
    ) -> Frame:
        """Send a request and return its matching response frame.

        Events and out-of-order/stale responses are retained in bounded queues.
        The method does not automatically retry: blindly retrying OTA_BEGIN or
        other state-changing commands could duplicate an operation.
        """
        if timeout <= 0:
            raise ValueError("timeout must be positive")
        cmd = int(command)

        with self._lock:
            is_open = getattr(self.transport, "is_open", True)
            if is_open is False:
                raise ServiceError("serial transport is closed")

            sequence = self._next_sequence()
            frame = Frame(FrameKind.REQUEST, cmd, sequence, bytes(payload))
            wire = encode_frame(frame, max_payload=self.parser.max_payload)

            written = self.transport.write(wire)
            if written is not None and written != len(wire):
                raise ServiceError(
                    f"short USB write: wrote {written} of {len(wire)} bytes"
                )
            flush = getattr(self.transport, "flush", None)
            if callable(flush):
                flush()

            deadline = time.monotonic() + timeout
            old_timeout = getattr(self.transport, "timeout", None)
            can_set_timeout = hasattr(self.transport, "timeout")
            try:
                while True:
                    remaining = deadline - time.monotonic()
                    if remaining <= 0:
                        raise ServiceTimeout(
                            f"timeout waiting for command 0x{cmd:04X} response"
                        )
                    if can_set_timeout:
                        self.transport.timeout = max(0.001, remaining)

                    chunk = self._read_some()
                    if not chunk:
                        continue

                    matched = None
                    for received in self.parser.feed(chunk):
                        if received.kind == FrameKind.EVENT:
                            self.events.append(received)
                            continue
                        if received.kind != FrameKind.RESPONSE:
                            self.unmatched.append(received)
                            continue
                        if received.sequence != sequence:
                            self.unmatched.append(received)
                            continue
                        if received.command != cmd:
                            raise ProtocolError(
                                "response command does not match request "
                                f"(expected 0x{cmd:04X}, got 0x{received.command:04X})"
                            )
                        if matched is None:
                            matched = received
                        else:
                            # A duplicate response must not hide a later event
                            # in the same USB read; keep it for diagnostics.
                            self.unmatched.append(received)

                    if matched is not None:
                        return matched
            finally:
                if can_set_timeout:
                    self.transport.timeout = old_timeout

    def request_json(
        self,
        command: int | Command,
        value: object | None = None,
        *,
        timeout: float = 2.0,
    ):
        """Send a JSON control payload and decode the matching JSON response."""
        payload = b"" if value is None else encode_json(value)
        response = self.request(command, payload, timeout=timeout)
        return decode_json(response.payload)

    def hello(self, *, timeout: float = 2.0) -> dict:
        """Perform the protocol-version handshake."""
        response = self.request_json(
            Command.HELLO,
            {
                "client": "Horizon Service Tool",
                "protocol_min": PROTOCOL_VERSION,
                "protocol_max": PROTOCOL_VERSION,
            },
            timeout=timeout,
        )
        if not isinstance(response, dict):
            raise ProtocolError("HELLO response must be a JSON object")
        device_version = response.get("service_protocol_version")
        if device_version != PROTOCOL_VERSION:
            raise ProtocolError(
                f"unsupported device service protocol version: {device_version!r}"
            )
        return response
