import random
import unittest

from elrs_bench import packets


VECTORS = (
    ("f000e000472a5149", 0),
    ("400908a1872c633a", 5),
    ("9c902013504e7083", 77),
    ("d476bd76de87ec17", 200),
    ("10dd59e8a4a1efde", 255),
    ("d90909090909096b", 130),
    ("6650c91b3656479a", 201),
)


def sealed(kind, body, key, nonce=0):
    crc = packets._crc(bytes([kind]) + body, key ^ nonce)
    return bytes([kind | (crc >> 8) << 2]) + body + bytes([crc & 0xFF])


def synthetic(values, key, nonce, switches=0):
    bits = sum(round((value - 988) * 1023 / 1024) << 10 * i for i, value in enumerate(values))
    return sealed(packets.RC_DATA, bits.to_bytes(5, "little") + bytes([switches]), key, nonce)


class PacketTest(unittest.TestCase):
    STICKS = (1234, 1876, 1050, 1600)

    def test_agrees_with_expresslrs(self):
        # Made by OTA.cpp of ExpressLRS 4.1.0 for UID bytes 2 to 5 of 12 34 56 78.
        key = ((0x56 ^ 4) << 8 | 0x78) & packets.KEY_MASK
        for text, nonce in VECTORS:
            packet = bytes.fromhex(text)
            self.assertEqual(packets.counter(packet, key), nonce)
            self.assertIsNone(packets.counter(packet[:3] + bytes([packet[3] ^ 1]) + packet[4:], key))

    def test_learns_the_key_and_reads_the_sticks(self):
        for seed in range(40):
            choose = random.Random(seed)
            key, first, finder = choose.randrange(1 << 14), choose.randrange(256), packets.KeyFinder()
            for number in sorted(choose.sample(range(4000), 20)):
                packet = synthetic(self.STICKS, key, (first + number) % 256, choose.randrange(256))
                finder.add(packet, 5000 + number * 3999.9 + choose.uniform(-60, 60))
                self.assertIn(finder.keys, ((), (key, key ^ 128), (key ^ 128, key)))
            self.assertIn(key, finder.keys)
            finder.add(sealed(packets.SYNC, bytes([80, 5, 27, 0, 1, 2]), key), 0)
            self.assertEqual(finder.keys, (key,))
        for got, want in zip(packets.sticks(packet), self.STICKS):
            self.assertAlmostEqual(got, want, delta=1)

    def test_noise_gives_no_key(self):
        choose, finder = random.Random(3), packets.KeyFinder()
        for number in range(60):
            finder.add(bytes([choose.randrange(64) << 2]) + choose.randbytes(7), number * 70000)
            self.assertEqual(finder.keys, ())

    def test_reads_switches(self):
        packet = synthetic(self.STICKS, 77, 2, switches=0x80 | 0x40 | 63)
        self.assertEqual(packets.first_switch(packet), 2000)
        self.assertEqual(packets.switch(packet), 2000)
        self.assertEqual(packets.switch(synthetic(self.STICKS, 77, 2, switches=0x40 | 32)), 1508)
        self.assertEqual([packets.switch_index(n) for n in range(16)], [0, 1, 2, 3, 4, 5, 6, 7, 1, 2, 3, 4, 5, 6, 7, 0])

    def test_reads_the_radio_counters(self):
        self.assertEqual(packets.sync(bytes([2, 160, 77, 27, 1 | 5 << 1, 0, 0, 0])), (160, 77, 8))
        self.assertIsNone(packets.sync(synthetic(self.STICKS, 77, 2)))

    def test_other_packet_kinds_have_no_sticks(self):
        self.assertIsNone(packets.sticks(b"\x02" + bytes(7)))


if __name__ == "__main__":
    unittest.main()
