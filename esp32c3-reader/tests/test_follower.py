import time
import unittest
from concurrent.futures import Future
from unittest import mock

from elrs_bench import follower, hopping, lora, packets
from tests.test_packets import sealed, synthetic

FALSE_START, TRUE_PHASE = 1700, 300


class InlinePool:
    def submit(self, function, *arguments):
        future = Future()
        future.set_result(function(*arguments))
        return future


class FakeRecorder:
    """A radio heard only in recordings that start in step with it, or by chance when untimed."""

    def __init__(self):
        self.now, self.count = 0, 0

    def earliest_us(self):
        return self.now

    def wide(self, tuned, when=0):
        self.now += 50000
        self.count += 1
        return (when or self.now + 137 * self.count), b""


class FollowerTest(unittest.TestCase):
    def test_recovers_from_a_false_first_detection(self):
        heard = []

        def decode(start, tuned, _):
            if not heard:
                heard.append("false")
                return [lora.Packet(FALSE_START, 5, bytes([2]) + bytes(7), True)]
            offset = (start - TRUE_PHASE - follower.LISTEN_AFTER_START_US) % 4000
            if min(offset, 4000 - offset) > 100:
                return []
            heard.append("true")
            return [lora.Packet(start - follower.LISTEN_AFTER_START_US, 5, bytes([2]) + bytes(7), True)]

        subject = follower.Follower(FakeRecorder(), on_status=lambda _: None)
        with mock.patch.object(lora, "decode_wide", decode):
            list(subject._sightings(InlinePool(), time.monotonic() + 0.5))
        self.assertGreater(heard.count("true"), 20)


    def test_follows_a_radio_from_its_packets_alone(self):
        """Learn key, sequence and counter of a simulated radio at 1:64, then read its switches."""
        key, first, offset, phase, interval = 0x1234, 76, 100, 700, 64
        sequence = hopping.sequences([4711 << hopping.KEY_BITS | key ^ hopping.SEED_FROM_KEY])[0]
        switches = (0, 32, 63, 0, 0, 0, 0, 3)  # SB, SC and SD, unused ones, transmit power

        def sent(start):
            number = round((start - phase) / 4000)
            nonce, index = (number + first) % 256, (number // 4 + offset) % 240
            if nonce % interval == 0:
                return None
            if index % 80 == 0 and nonce % 4 == 2:
                data = sealed(packets.SYNC, bytes([index, nonce, 27, 2 << 1, 0, 0]), key)
            else:
                data = synthetic((1700, 1500, 1000, 1300), key, nonce, 0x80 | switches[packets.switch_index(nonce)])
            return lora.Packet(phase + number * 4000, int(sequence[index]), data, True)

        class Recorder(FakeRecorder):
            def channel(self, channel, when):
                self.now = when + 45000
                return when, b""

        def heard(start, wanted):
            aim = (start - follower.LISTEN_AFTER_START_US - phase) % 4000
            packet = sent(start - follower.LISTEN_AFTER_START_US) if min(aim, 4000 - aim) < 300 else None
            return [packet] if packet and wanted(packet.channel) else []

        def wide(start, tuned, _):
            return heard(start, lambda channel: abs(2400.4 + channel - tuned) < 8)

        def narrow(start, channel, _, inverted):
            return heard(start, lambda c: c == channel)

        class InlineExecutor(InlinePool):
            def __init__(self, _): pass
            def __enter__(self): return self
            def __exit__(self, *_): pass

        subject, readings = follower.Follower(Recorder(), on_status=lambda _: None), []
        with (mock.patch.object(lora, "decode_wide", wide), mock.patch.object(lora, "decode_channel", narrow),
              mock.patch.object(follower, "ProcessPoolExecutor", InlineExecutor),
              mock.patch.object(follower, "SWITCH_REFRESH_S", 0)):
            for reading in subject.readings(time.monotonic() + 50):
                readings.append(reading)
                if len(readings) == 300:
                    break
        self.assertEqual(len(readings), 300)
        self.assertEqual(readings[-1].switches, (2000, 1000, 1508, 2000))
        self.assertGreater(subject.received / subject.requested, 0.9)


if __name__ == "__main__":
    unittest.main()
