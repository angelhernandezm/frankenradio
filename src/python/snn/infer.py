"""
Run a trained MotionSNN over a live stream of BLE events.

    python infer.py --source mock                       # simulated room, prints accuracy
    python infer.py --source socket --socket /run/frankenRadio/events.sock

The socket source expects one JSON object per line:
    {"t": 1730271234.512, "dev": "a3f9c01b22de", "event": "rssi", "rssi": -67}
The daemon doesn't emit this stream yet; see README.md.
"""

import argparse
import json
import os
import random
import socket
from typing import Iterator

import torch

from encoding import SpikeEncoder
from events import Event, MockBleEnvironment, LABELS
from model import MotionSNN


def mock_windows(encoder: SpikeEncoder, count: int, seed: int) -> Iterator[tuple[list[Event], float, int]]:
    rng = random.Random(seed)
    room = MockBleEnvironment(num_devices=rng.randint(4, 10), seed=seed)
    for i in range(count):
        t0 = i * encoder.window
        label = rng.choice(list(LABELS))
        yield room.window(label, encoder.window, t0), t0, label


def socket_windows(path: str, window: float) -> Iterator[tuple[list[Event], float, None]]:
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.connect(path)
        buf, t0 = [], None
        for line in s.makefile("r", encoding="utf-8"):
            if not line.strip():
                continue
            e = Event.from_json(json.loads(line))
            t0 = e.t if t0 is None else t0
            while e.t >= t0 + window:   # close every window this event has moved past
                yield buf, t0, None
                buf, t0 = [], t0 + window
            buf.append(e)
        if buf:   # daemon closed the stream: flush the partial window
            yield buf, t0, None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default=os.path.join(os.path.dirname(__file__), "models", "motion_snn.pt"))
    parser.add_argument("--source", choices=["mock", "socket"], default="mock")
    parser.add_argument("--socket", default="/run/frankenRadio/events.sock")
    parser.add_argument("--windows", type=int, default=40, help="number of mock windows")
    parser.add_argument("--seed", type=int, default=7)
    args = parser.parse_args()

    checkpoint = torch.load(args.model, map_location="cpu")
    encoder = SpikeEncoder(**checkpoint["encoder"])
    model = MotionSNN(encoder.num_inputs)
    model.load_state_dict(checkpoint["state_dict"])
    model.eval()

    if args.source == "mock":
        windows = mock_windows(encoder, args.windows, args.seed)
    else:
        windows = socket_windows(args.socket, encoder.window)

    seen = correct = 0
    with torch.no_grad():
        for events, t0, truth in windows:
            spikes = model(encoder.encode(events, t0).unsqueeze(1))   # add batch dim: (time, 1, inputs)
            pred = MotionSNN.predict(spikes).item()
            counts = spikes.sum(dim=0).squeeze(0).int().tolist()
            line = f"t={t0:10.1f}  events={len(events):4d}  spikes={counts}  -> {LABELS[pred]}"
            if truth is not None:
                seen += 1
                correct += pred == truth
                line += f"  (truth: {LABELS[truth]})"
            print(line)

    if seen:
        print(f"accuracy on {seen} unseen windows: {correct / seen:.3f}")


if __name__ == "__main__":
    main()
