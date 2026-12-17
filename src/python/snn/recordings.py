# File: recordings.py
# Written by: Angel Hernandez
# Description: Turns recordings made with record.py into labelled training windows
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
Turns recordings made with record.py into labelled training windows.

A window is used only if every event in it carries the same label, "empty" or "motion".
Windows that span a label change, or that are labelled "none", are encoded (so each
device's RSSI baseline keeps up to date) but not used.
"""

import glob
import json
import os

import numpy as np

from encoding import SpikeEncoder
from events import Event, LABELS

LABEL_IDS = {name: i for i, name in LABELS.items()}


def recording_files(paths: list[str]) -> list[str]:
    """Expand files and folders into a list of recording files.

    Args:
        paths: .jsonl files, or folders containing them.

    Returns:
        The recording files, folders' contents sorted by name.
    """
    files = []
    for p in paths:
        files += sorted(glob.glob(os.path.join(p, "*.jsonl"))) if os.path.isdir(p) else [p]
    return files


def load_recording(path: str, encoder: SpikeEncoder) -> tuple[list[np.ndarray], list[int]]:
    """Encode one recording into labelled windows, in time order.

    Args:
        path: The .jsonl file from record.py.
        encoder: The encoder; it is reset first, since ids belong to one daemon run.

    Returns:
        (spike arrays, labels) for the windows whose events all share one label.
    """
    events, labels = [], []
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.strip():
                obj = json.loads(line)
                events.append(Event.from_json(obj))
                labels.append(obj.get("label", "none"))

    xs, ys = [], []
    if not events:
        return xs, ys

    encoder.reset()   # device ids (and baselines) belong to one daemon run
    t0, i = events[0].t, 0
    while i < len(events):
        j = i
        while j < len(events) and events[j].t < t0 + encoder.window:
            j += 1
        spikes = encoder.encode(events[i:j], t0)
        window_labels = set(labels[i:j])
        if len(window_labels) == 1 and (label := window_labels.pop()) in LABEL_IDS:
            xs.append(spikes)
            ys.append(LABEL_IDS[label])
        t0, i = t0 + encoder.window, j
    return xs, ys
