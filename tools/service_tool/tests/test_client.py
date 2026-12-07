import unittest
from concurrent.futures import ThreadPoolExecutor

from tools.service_tool.client import ProtocolError, ServiceClient, ServiceError, ServiceTimeout
from tools.service_tool.protocol import Command, Frame, FrameKind, FrameParser, decode_json, encode_frame, encode_json


class FakeSerial:
    def __init__(self, responder=None, *, timeout=0.1, max_write=None):
        self.timeout = timeout
        self.is_open = True
        self.responder = responder
        self.max_write = max_write
        self.rx = bytearray()
        self.tx_parser = FrameParser()
        self.writes = []

    @property
    def in_waiting(self):
        return len(self.rx)

    def write(self, data):
        if self.max_write is not None:
            data = data[:self.max_write]
        self.writes.append(bytes(data))
        for frame in self.tx_parser.feed(data):
            if self.responder:
                response = self.responder(frame)
                if response:
                    if isinstance(response, Frame):
                        self.rx.extend(encode_frame(response))
                    else:
                        for item in response:
                            self.rx.extend(encode_frame(item))
        return len(data)

    def read(self, size=1):
        if not self.rx:
            return b""
        size = max(1, min(size, len(self.rx)))
        out = bytes(self.rx[:size])
        del self.rx[:size]
        return out

    def flush(self):
        pass


class ServiceClientTests(unittest.TestCase):
    def test_request_response_round_trip(self):
        def responder(request):
            return Frame(FrameKind.RESPONSE, request.command, request.sequence, b"ack")

        serial = FakeSerial(responder)
        client = ServiceClient(serial)
        response = client.request(Command.GET_INFO, timeout=0.1)
        self.assertEqual(response.payload, b"ack")
        self.assertEqual(response.sequence, 1)
        self.assertEqual(serial.timeout, 0.1)

    def test_json_request_response(self):
        def responder(request):
            data = decode_json(request.payload)
            return Frame(
                FrameKind.RESPONSE, request.command, request.sequence,
                encode_json({"echo": data, "service_protocol_version": 1}),
            )

        client = ServiceClient(FakeSerial(responder))
        result = client.request_json(Command.HELLO, {"client": "test"}, timeout=0.1)
        self.assertEqual(result["echo"]["client"], "test")

    def test_hello_checks_protocol_version(self):
        def responder(request):
            return Frame(
                FrameKind.RESPONSE, request.command, request.sequence,
                encode_json({"service_protocol_version": 1, "os_id": "horizon"}),
            )

        result = ServiceClient(FakeSerial(responder)).hello(timeout=0.1)
        self.assertEqual(result["os_id"], "horizon")

    def test_event_does_not_consume_request_response(self):
        def responder(request):
            return [
                Frame(FrameKind.EVENT, Command.GET_LOG, 0, b"boot"),
                Frame(FrameKind.RESPONSE, request.command, request.sequence, b"done"),
            ]

        client = ServiceClient(FakeSerial(responder))
        response = client.request(Command.GET_INFO, timeout=0.1)
        self.assertEqual(response.payload, b"done")
        self.assertEqual(client.events[0].payload, b"boot")

    def test_event_after_response_in_same_read_is_not_lost(self):
        def responder(request):
            return [
                Frame(FrameKind.RESPONSE, request.command, request.sequence, b"done"),
                Frame(FrameKind.EVENT, Command.GET_LOG, 0, b"after-response"),
            ]

        client = ServiceClient(FakeSerial(responder))
        response = client.request(Command.GET_INFO, timeout=0.1)
        self.assertEqual(response.payload, b"done")
        self.assertEqual(client.events[0].payload, b"after-response")

    def test_unmatched_old_response_is_queued(self):
        def responder(request):
            return [
                Frame(FrameKind.RESPONSE, request.command, request.sequence - 1, b"old"),
                Frame(FrameKind.RESPONSE, request.command, request.sequence, b"current"),
            ]

        client = ServiceClient(FakeSerial(responder))
        response = client.request(Command.GET_INFO, timeout=0.1)
        self.assertEqual(response.payload, b"current")
        self.assertEqual(client.unmatched[0].payload, b"old")

    def test_concurrent_calls_are_serialized_with_unique_sequences(self):
        def responder(request):
            return Frame(FrameKind.RESPONSE, request.command, request.sequence, b"ok")

        client = ServiceClient(FakeSerial(responder))
        with ThreadPoolExecutor(max_workers=4) as pool:
            responses = list(pool.map(
                lambda _: client.request(Command.GET_INFO, timeout=0.1), range(4)
            ))
        self.assertEqual(sorted(frame.sequence for frame in responses), [1, 2, 3, 4])

    def test_response_with_wrong_command_is_protocol_error(self):
        def responder(request):
            return Frame(
                FrameKind.RESPONSE, int(Command.GET_LOG), request.sequence, b"wrong",
            )

        with self.assertRaises(ProtocolError):
            ServiceClient(FakeSerial(responder)).request(Command.GET_INFO, timeout=0.1)

    def test_timeout_without_response(self):
        client = ServiceClient(FakeSerial())
        with self.assertRaises(ServiceTimeout):
            client.request(Command.GET_INFO, timeout=0.02)

    def test_closed_transport_is_rejected(self):
        serial = FakeSerial()
        serial.is_open = False
        with self.assertRaises(ServiceError):
            ServiceClient(serial).request(Command.GET_INFO, timeout=0.1)

    def test_short_write_is_rejected(self):
        serial = FakeSerial(max_write=2)
        with self.assertRaises(ServiceError):
            ServiceClient(serial).request(Command.GET_INFO, timeout=0.1)

    def test_invalid_transport_is_rejected(self):
        with self.assertRaises(TypeError):
            ServiceClient(object())


if __name__ == "__main__":
    unittest.main()
