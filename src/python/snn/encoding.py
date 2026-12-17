# File: encoding.py
# Written by: Angel Hernandez
# Description: Turns windows of Bluetooth events into spike arrays for the SNN
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
Turns a window of BLE events into a spike array of shape (num_steps, num_inputs).

Each device is mapped (by its hashed address) to one of `num_slots` slots, and
each slot has three input neurons:
    0 - an advertisement arrived
    1 - RSSI is at least `delta_db` above the device's baseline
    2 - RSSI is at least `delta_db` below the baseline

The baseline is a running average per device. Comparing against it, and not
against the previous reading, keeps ordinary +/-1 dB noise from producing spikes.

Plain NumPy, so inference with ONNX Runtime (e.g. on the Pi) doesn't need PyTorch.
"""

import numpy as np

from events import Event

CHANNELS_PER_SLOT = 3


class SpikeEncoder:
    """Encodes Bluetooth events into spikes: per device slot, one neuron for each advertisement,
    one for RSSI above the device's running baseline and one for RSSI below it.
    """
    def __init__(self, num_slots: int = 16, num_steps: int = 50, window: float = 5.0,
                 delta_db: float = 3.0, alpha: float = 0.1):
        """Create an encoder.

        Args:
            num_slots: Device slots; each device is mapped to one by its id.
            num_steps: Time steps per window.
            window: Window length in seconds.
            delta_db: How far (dB) RSSI must move from the baseline to spike.
            alpha: How fast the baseline follows new readings (0..1).
        """
        self.num_slots = num_slots
        self.num_steps = num_steps
        self.window = window
        self.delta_db = delta_db
        self.alpha = alpha   # how fast the baseline follows new readings
        self.baseline: dict[str, float] = {}
        self.last_deviations: set[str] = set()   # devices whose RSSI left their baseline in the last window

    @property
    def num_inputs(self) -> int:
        """Number of input neurons: 3 per device slot."""
        return self.num_slots * CHANNELS_PER_SLOT

    def config(self) -> dict:
        """Get the settings needed to recreate this encoder (saved with the model).

        Returns:
            The constructor arguments as a dict.
        """
        return {"num_slots": self.num_slots, "num_steps": self.num_steps,
                "window": self.window, "delta_db": self.delta_db, "alpha": self.alpha}

    def reset(self):
        """Forget every device's baseline, e.g. at the start of a recording or reconnect."""
        self.baseline.clear()

    def encode(self, events: list[Event], t0: float) -> np.ndarray:
        """Encode the events in [t0, t0 + window) as spikes.

        Baselines carry over between calls. Afterwards, last_deviations holds the ids of the
        devices whose RSSI left their baseline in this window.

        Args:
            events: The window's events.
            t0: Window start, in the events' time base.

        Returns:
            Spikes of shape (num_steps, num_inputs), 0.0 or 1.0.
        """
        spikes = np.zeros((self.num_steps, self.num_inputs), dtype=np.float32)
        self.last_deviations = set()
        step_len = self.window / self.num_steps

        for e in events:
            step = int((e.t - t0) / step_len)
            if not 0 <= step < self.num_steps:
                continue

            base = (int(e.dev, 16) % self.num_slots) * CHANNELS_PER_SLOT
            spikes[step, base] = 1.0

            ref = self.baseline.get(e.dev)
            if ref is None:
                self.baseline[e.dev] = float(e.rssi)
                continue

            if e.rssi - ref >= self.delta_db:
                spikes[step, base + 1] = 1.0
                self.last_deviations.add(e.dev)
            elif ref - e.rssi >= self.delta_db:
                spikes[step, base + 2] = 1.0
                self.last_deviations.add(e.dev)
            self.baseline[e.dev] = (1 - self.alpha) * ref + self.alpha * e.rssi

        return spikes
