import unittest

from tools.service_tool.protocol import (
    Command,
    Frame,
    FrameKind,
    FrameParser,
    MAX_PAYLOAD,
    decode_json,
    encode_frame,
    encode_json,
)


class FrameCodecTests(unittest.TestCase):
    def test_round_trip_binary_frame(self):
        original = Frame(
            kind=FrameKind.REQUEST,
            command=Command.OTA_DATA,
            sequence=0x12345678,
            payload=b"\x00\x01firmware\xff",
        )
        self.assertEqual(FrameParser().feed(encode_frame(original)), [original])

    def test_round_trip_json_payload(self):
        value = {"board": "crowpanel-adv-35", "os": "horizon", "ready": True}
        self.assertEqual(decode_json(encode_json(value)), value)

    def test_empty_payload(self):
        original = Frame(FrameKind.REQUEST, Command.HELLO, 1)
        self.assertEqual(FrameParser().feed(encode_frame(original)), [original])

    def test_fragmented_header_and_payload(self):
        wire = encode_frame(Frame(FrameKind.RESPONSE, Command.GET_INFO, 7, b"device-info"))
        parser = FrameParser()
        self.assertEqual(parser.feed(wire[:3]), [])
        self.assertEqual(parser.feed(wire[3:11]), [])
        self.assertEqual(parser.feed(wire[11:]), [
            Frame(FrameKind.RESPONSE, Command.GET_INFO, 7, b"device-info")
        ])
        self.assertEqual(parser.buffered_bytes, 0)

    def test_magic_split_across_reads_after_noise(self):
        wire = encode_frame(Frame(FrameKind.EVENT, Command.GET_LOG, 0, b"log"))
        parser = FrameParser()
        self.assertEqual(parser.feed(b"noiseHST"), [])
        self.assertEqual(parser.feed(wire[3:]), [
            Frame(FrameKind.EVENT, Command.GET_LOG, 0, b"log")
        ])

    def test_multiple_frames_in_one_read(self):
        frames = [
            Frame(FrameKind.REQUEST, Command.HELLO, 1),
            Frame(FrameKind.REQUEST, Command.GET_INFO, 2),
            Frame(FrameKind.RESPONSE, Command.GET_INFO, 2, b"{}"),
        ]
        wire = b"".join(encode_frame(frame) for frame in frames)
        self.assertEqual(FrameParser().feed(wire), frames)

    def test_noise_before_valid_frame_is_discarded(self):
        parser = FrameParser()
        expected = Frame(FrameKind.RESPONSE, Command.HELLO, 3, b"ok")
        result = parser.feed(b"random-noise" + encode_frame(expected))
        self.assertEqual(result, [expected])
        self.assertGreater(parser.discarded_bytes, 0)

    def test_bad_crc_is_rejected_and_parser_resynchronizes(self):
        parser = FrameParser()
        damaged = bytearray(encode_frame(
            Frame(FrameKind.RESPONSE, Command.GET_INFO, 4, b"payload")
        ))
        damaged[-5] ^= 0x40
        expected = Frame(FrameKind.RESPONSE, Command.HELLO, 5, b"next")
        self.assertEqual(parser.feed(bytes(damaged) + encode_frame(expected)), [expected])
        self.assertEqual(parser.crc_errors, 1)

    def test_oversized_advertised_payload_is_rejected(self):
        import struct

        # A syntactically valid header that advertises more than MAX_PAYLOAD.
        bad = struct.pack("<4sBBHII", b"HST1", 1, 1, 1, 9, MAX_PAYLOAD + 1)
        expected = Frame(FrameKind.RESPONSE, Command.HELLO, 10, b"ok")
        parser = FrameParser()
        self.assertEqual(parser.feed(bad + encode_frame(expected)), [expected])
        self.assertGreater(parser.invalid_headers, 0)

    def test_payload_limit_is_enforced_by_encoder(self):
        frame = Frame(FrameKind.REQUEST, Command.OTA_DATA, 11, b"x" * (MAX_PAYLOAD + 1))
        with self.assertRaises(ValueError):
            encode_frame(frame)

    def test_encoder_rejects_out_of_range_fields(self):
        with self.assertRaises(ValueError):
            encode_frame(Frame(FrameKind.REQUEST, 0x10000, 1))
        with self.assertRaises(ValueError):
            encode_frame(Frame(FrameKind.REQUEST, Command.HELLO, -1))

    def test_parser_retains_only_possible_partial_magic(self):
        parser = FrameParser()
        self.assertEqual(parser.feed(b"not-a-frame"), [])
        self.assertLessEqual(parser.buffered_bytes, 3)


if __name__ == "__main__":
    unittest.main()
