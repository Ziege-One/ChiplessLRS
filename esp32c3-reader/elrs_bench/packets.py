"""ELRS 4.x over-the-air packets: checksum key recovery, sticks, switches and sync data."""
from typing import NamedTuple

import numpy as np

CRC_POLY = 0x2E57
KEY_MASK = (1 << 14) - 1
COUNTERS = 256
PACKET_US = 4000
RC_DATA, SYNC = 0, 2
SWITCH_LOW_US, SWITCH_HIGH_US = 1000, 2000
POWER_INDEX = 7  # this turn carries the transmit power instead of a switch
TELEMETRY_INTERVALS = (0, 128, 64, 32, 16, 8, 4, 2)  # every how many packets the receiver replies


class Sync(NamedTuple):
    sequence_index: int
    nonce: int
    telemetry_interval: int


def _crc(data, key=0):
    for byte in data:
        key ^= byte << 6
        for _ in range(8):
            key = ((key << 1) ^ CRC_POLY if key & 0x2000 else key << 1) & KEY_MASK
    return key


def effective_key(packet):
    """Return the only checksum start value under which the packet is valid.

    That is the link's key in a sync packet, and the key XOR the packet counter in all others.
    """
    body = bytes([packet[0] & 3]) + packet[1:7]
    # The checksum is linear, so its difference from the one for key 0 can be shifted back out.
    key = _crc(body) ^ ((packet[0] >> 2) << 8 | packet[7])
    for _ in range(8 * len(body)):
        key = (key ^ CRC_POLY) >> 1 | 0x2000 if key & 1 else key >> 1
    return key


def counter(packet, key):
    """Return the radio's 8-bit packet counter, or None when the packet is not valid for this key."""
    difference = effective_key(packet) ^ key
    if packet[0] & 3 == SYNC:
        return None if difference else packet[2]
    return difference if difference < COUNTERS else None


class KeyFinder:
    """Accumulates packets until one checksum key explains them and their times.

    A packet shows the upper six bits of the key, and the lower eight mixed with the packet counter.
    The counter goes up by one every 4 ms, which separates the two. Only the top bit of the counter
    stays unknown, because adding 128 and flipping that bit are the same: that leaves two keys until
    a sync packet, or the hop sequence, tells which one it is.
    """

    MIN_VOTES, MIN_LEAD = 5, 2

    def __init__(self):
        self._seen = []  # (start us, effective key)
        self._synced = set()
        self.keys = ()

    def add(self, packet, start_us):
        key = effective_key(packet)
        if packet[0] & 3 == SYNC:
            self._synced.add(key)
        else:
            self._seen.append((start_us, key))
        self.keys = self._explain()

    def _explain(self):
        groups = {}
        for start_us, key in self._seen:
            groups.setdefault(key >> 8, []).append((start_us, key & 255))
        if not groups:
            return ()
        upper, group = max(groups.items(), key=lambda item: len(item[1]))
        if len(group) < self.MIN_VOTES:
            return ()
        # A strong packet shows up on several channels at once, and counts only once.
        distinct = {(round((start_us - group[0][0]) / PACKET_US), low) for start_us, low in group}
        numbers, lows = np.array(sorted(distinct)).T
        # The other half of the first counters would only give the same votes to the other keys.
        votes = np.array([np.bincount(lows ^ (numbers + first) % COUNTERS, minlength=COUNTERS)
                          for first in range(COUNTERS // 2)])
        second, best = np.partition(votes.ravel(), -2)[-2:]
        if best < self.MIN_VOTES or best - second < self.MIN_LEAD:
            return ()
        low = int(votes.argmax()) % COUNTERS
        keys = (upper << 8 | low, upper << 8 | low ^ 128)
        return tuple(key for key in keys if key in self._synced) or keys


def sticks(packet):
    """Return (roll, pitch, throttle, yaw) in microseconds, or None for other packet kinds."""
    if packet[0] & 3 != RC_DATA:
        return None
    bits = int.from_bytes(packet[1:6], "little")
    return tuple(round(988 + (bits >> 10 * i & 1023) * 1024 / 1023) for i in range(4))


def sync(packet):
    """Return the radio's own counters, or None for other packet kinds."""
    if packet[0] & 3 != SYNC:
        return None
    return Sync(packet[1], packet[2], TELEMETRY_INTERVALS[packet[4] >> 1 & 7])


def switch_bits(packet):
    """Return the raw bits of the switch turn in a stick packet. The bit above them is for telemetry."""
    return packet[6] & 0x3F


def switch_index(nonce):
    """Return which switch a packet carries: 0 is AUX2. The order shifts by one every 8 packets."""
    return ((nonce & 7) + (nonce >> 3 & 1)) % 8


def first_switch(packet):
    """Return AUX1, the arm state, which travels in every stick packet, in microseconds."""
    return SWITCH_HIGH_US if packet[6] & 0x80 else SWITCH_LOW_US


def switch(packet):
    """Return the value of the switch a stick packet carries, in microseconds."""
    return round(SWITCH_LOW_US + switch_bits(packet) * (SWITCH_HIGH_US - SWITCH_LOW_US) / 63)
