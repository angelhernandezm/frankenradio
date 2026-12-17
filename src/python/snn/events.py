# File: events.py
# Written by: Angel Hernandez
# Description: Bluetooth event type, device hashing, and a simulated room for training and tests
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
BLE events and a mock environment that produces them.

The real source will be the FrankenRadio daemon (BlueZ InterfacesAdded /
PropertiesChanged signals). Until that stream exists, MockBleEnvironment
simulates a room with fixed devices so the rest of the pipeline can be built
and tested.
"""

import hashlib
import random
from dataclasses import dataclass

EMPTY = 0   # nobody moving in the room
MOTION = 1  # someone walking around
LABELS = {EMPTY: "empty", MOTION: "motion"}


@dataclass
class Event:
    """One Bluetooth reading, as streamed by the daemon."""
    t: float      # seconds
    dev: str      # hashed device address, never the raw MAC
    kind: str     # "added" (first time seen) or "rssi" (new advertisement)
    rssi: int     # dBm

    @staticmethod
    def from_json(obj: dict) -> "Event":
        """Create an Event from one line of the daemon's event stream.

        Args:
            obj: The parsed JSON object, with t, dev, event and rssi.

        Returns:
            The event.
        """
        return Event(t=float(obj["t"]), dev=str(obj["dev"]), kind=str(obj["event"]), rssi=int(obj["rssi"]))


def hash_device(address: str) -> str:
    """Hash a device address into a 12-hex-digit id, as the simulator's stand-in for the daemon's ids.

    Args:
        address: The device address.

    Returns:
        The id.
    """
    return hashlib.sha256(address.encode("utf-8")).hexdigest()[:12]


@dataclass
class _Device:
    """A simulated always-on device in the room."""
    address: str
    base_rssi: float   # typical signal strength at the Pi
    interval: float    # seconds between advertisements


class MockBleEnvironment:
    """
    A room with a few always-on BLE devices (TV, speaker, fridge...).

    - EMPTY windows: stable RSSI with small noise, plus the odd far-away
      device passing by (so "a new device appeared" alone doesn't mean motion).
    - MOTION windows: a person crosses the line of sight to some devices,
      which absorbs 2.4 GHz signal and drops RSSI for a moment. Sometimes
      their phone shows up too, under a random (rotated) address.
    """

    def __init__(self, num_devices: int = 6, seed: int | None = None):
        """Create a simulated room.

        Args:
            num_devices: Number of always-on devices.
            seed: Random seed, for repeatable rooms.
        """
        self.rng = random.Random(seed)
        self.devices = [
            _Device(address=f"AA:BB:CC:00:00:{i:02X}",
                    base_rssi=self.rng.uniform(-80, -50),
                    interval=self.rng.uniform(0.1, 0.6))
            for i in range(num_devices)
        ]

    def window(self, label: int, duration: float = 5.0, t0: float = 0.0) -> list[Event]:
        """Simulate one window of Bluetooth events.

        Args:
            label: EMPTY or MOTION.
            duration: Window length in seconds.
            t0: Time of the window's start.

        Returns:
            The window's events, sorted by time.
        """
        rng = self.rng
        events: list[Event] = []

        # Body-shadowing episodes: (device index, start, end, attenuation dB)
        shadows = []
        if label == MOTION:
            for _ in range(rng.randint(2, 5)):
                start = rng.uniform(0, duration - 0.5)
                shadows.append((rng.randrange(len(self.devices)), start,
                                start + rng.uniform(0.4, 1.5), rng.uniform(5, 15)))

        for i, d in enumerate(self.devices):
            dev = hash_device(d.address)
            t = rng.uniform(0, d.interval)
            while t < duration:
                rssi = d.base_rssi + rng.gauss(0, 1.0)
                for idx, start, end, att in shadows:
                    if idx == i and start <= t <= end:
                        rssi -= att
                events.append(Event(t0 + t, dev, "rssi", round(rssi)))
                t += d.interval * rng.uniform(0.8, 1.2)

        # A far-away passer-by can appear in either class
        if rng.random() < 0.3:
            events += self._transient(t0, duration, base=-92, swing=2)

        # The walker's own phone, when it's advertising
        if label == MOTION and rng.random() < 0.5:
            events += self._transient(t0, duration, base=-65, swing=6)

        events.sort(key=lambda e: e.t)
        return events

    def _transient(self, t0: float, duration: float, base: float, swing: float) -> list[Event]:
        """Simulate a short-lived device (a passer-by or a phone) with a random address.

        Args:
            t0: Time of the window's start.
            duration: Window length in seconds.
            base: Typical RSSI in dBm.
            swing: Random variation around it, in dB.

        Returns:
            The device's events.
        """
        rng = self.rng
        dev = hash_device(f"rand-{rng.getrandbits(48):012x}")
        start = rng.uniform(0, duration * 0.7)
        t, out = start, []
        while t < min(duration, start + rng.uniform(1, 3)):
            out.append(Event(t0 + t, dev, "added" if not out else "rssi",
                             round(base + rng.uniform(-swing, swing))))
            t += rng.uniform(0.1, 0.4)
        return out
