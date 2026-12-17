# File: infer.py
# Written by: Angel Hernandez
# Description: Runs the motion SNN (PyTorch or ONNX Runtime) on simulated or live Bluetooth events
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
Run the trained motion SNN over a stream of BLE events.

    python infer.py --source mock                     # simulated room, prints accuracy
    python infer.py --source socket                   # live events from the FrankenRadio daemon
    python infer.py --source socket --backend onnx    # same, with ONNX Runtime (no PyTorch needed)

The socket source reads one JSON object per line, as the daemon streams them:
    {"t": 1765512000.123, "dev": "a3f9c01b22de", "event": "rssi", "rssi": -67}

Backends:
    torch  models/motion_snn.pt    needs torch + snntorch (train.py writes it)
    onnx   models/motion_snn.onnx  needs onnxruntime + numpy (export_onnx.py writes it)
"""

import argparse
import json
import os
import random
import socket
from typing import Callable, Iterator

import numpy as np

from encoding import SpikeEncoder
from events import Event, MockBleEnvironment, LABELS

MODELS_DIR = os.path.join(os.path.dirname(__file__), "models")
EVENTS_SOCKET = "/run/frankenRadio/frankenRadio_events.sock"


def mock_windows(encoder: SpikeEncoder, count: int, seed: int) -> Iterator[tuple[list[Event], float, int]]:
    """Generate windows from a simulated room, with their true labels.

    Args:
        encoder: Gives the window length.
        count: Number of windows.
        seed: Random seed.

    Yields:
        (events, window start, true label).
    """
    rng = random.Random(seed)
    room = MockBleEnvironment(num_devices=rng.randint(4, 10), seed=seed)
    for i in range(count):
        t0 = i * encoder.window
        label = rng.choice(list(LABELS))
        yield room.window(label, encoder.window, t0), t0, label


def socket_windows(path: str, window: float) -> Iterator[tuple[list[Event], float, None]]:
    """Read the daemon's event stream and cut it into windows.

    Args:
        path: The events socket.
        window: Window length in seconds.

    Yields:
        (events, window start, None): live data has no true label.

    Raises:
        OSError: The socket is missing or the daemon refused the connection.
    """
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
        s.connect(path)
        print(f"listening on {path} (start discovery in the web app if nothing arrives)")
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


def load_torch(path: str) -> tuple[SpikeEncoder, Callable[[np.ndarray], np.ndarray]]:
    """Load the PyTorch model (needs torch and snntorch).

    Args:
        path: The .pt file written by train.py.

    Returns:
        (encoder, run), where run maps input spikes (time, batch, inputs) to output spikes.
    """
    import torch
    from model import MotionSNN

    checkpoint = torch.load(path, map_location="cpu")
    encoder = SpikeEncoder(**checkpoint["encoder"])
    model = MotionSNN(encoder.num_inputs)
    model.load_state_dict(checkpoint["state_dict"])
    model.eval()

    def run(x: np.ndarray) -> np.ndarray:
        """Run the model on input spikes without tracking gradients.

        Args:
            x: Input spikes, (time, batch, inputs).

        Returns:
            Output spikes, (time, batch, outputs).
        """
        with torch.no_grad():
            return model(torch.from_numpy(x)).numpy()

    return encoder, run


def load_onnx(path: str) -> tuple[SpikeEncoder, Callable[[np.ndarray], np.ndarray]]:
    """Load the ONNX model (needs onnxruntime and numpy only).

    Args:
        path: The .onnx file written by export_onnx.py; the encoder settings are read from it.

    Returns:
        (encoder, run), where run maps input spikes (time, batch, inputs) to output spikes.
    """
    import onnxruntime as ort

    session = ort.InferenceSession(path, providers=["CPUExecutionProvider"])
    encoder = SpikeEncoder(**json.loads(session.get_modelmeta().custom_metadata_map["encoder"]))
    return encoder, lambda x: session.run(None, {"spikes_in": x})[0]


def main():
    """Parse the command line and print a prediction for every window."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--backend", choices=["torch", "onnx"], default="torch")
    parser.add_argument("--model", help="model file (default: models/motion_snn.pt or .onnx)")
    parser.add_argument("--source", choices=["mock", "socket"], default="mock")
    parser.add_argument("--socket", default=EVENTS_SOCKET)
    parser.add_argument("--windows", type=int, default=40, help="number of mock windows")
    parser.add_argument("--seed", type=int, default=7)
    args = parser.parse_args()

    default_model = "motion_snn.pt" if args.backend == "torch" else "motion_snn.onnx"
    model_path = args.model or os.path.join(MODELS_DIR, default_model)
    encoder, run = (load_torch if args.backend == "torch" else load_onnx)(model_path)
    print(f"{args.backend} backend, model {model_path}")

    if args.source == "mock":
        windows = mock_windows(encoder, args.windows, args.seed)
    else:
        windows = socket_windows(args.socket, encoder.window)

    seen = correct = 0
    try:
        for events, t0, truth in windows:
            spikes = run(encoder.encode(events, t0)[:, None, :])   # add batch dim: (time, 1, inputs)
            counts = spikes.sum(axis=0)[0].astype(int)
            pred = int(counts.argmax())
            line = f"t={t0:14.1f}  events={len(events):4d}  spikes={counts.tolist()}  -> {LABELS[pred]}"
            if truth is not None:
                seen += 1
                correct += pred == truth
                line += f"  (truth: {LABELS[truth]})"
            print(line, flush=True)
    except KeyboardInterrupt:
        pass

    if seen:
        print(f"accuracy on {seen} unseen windows: {correct / seen:.3f}")


if __name__ == "__main__":
    main()
