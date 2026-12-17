# File: record.py
# Written by: Angel Hernandez
# Description: Records the daemon's live event stream with labels, to train on a real room
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
Record labelled Bluetooth events from the FrankenRadio daemon, to train the SNN on your real room.

    python record.py                                # type e, m or n + Enter to change the label, q to stop
    python record.py --label empty --minutes 10     # one label for a fixed time, no typing

Every event from the daemon's events socket is saved with the label in force when it arrived,
one JSON object per line, in recordings/<date>-<time>.jsonl:

    {"t": 1765512000.123, "dev": "a3f9c01b22de", "event": "rssi", "rssi": -67, "label": "motion"}

Labels:
    empty   nobody moving in the room (you can be out of the room, or sitting still)
    motion  someone walking around, between the Pi and the devices around it
    none    not used for training, e.g. while you walk back to the keyboard

Start discovery in the web app first, or nothing arrives. Then:
    python train.py --recordings recordings/
"""

import argparse
import json
import os
import socket
import sys
import threading
import time

from infer import EVENTS_SOCKET

KEYS = {"e": "empty", "m": "motion", "n": "none"}
RECORDINGS_DIR = os.path.join(os.path.dirname(__file__), "recordings")


class Recorder:
    """Saves every event from the daemon's events socket with the current label."""
    def __init__(self, path: str, out_path: str, label: str):
        """Connect to the events socket and open the output file.

        Args:
            path: The events socket.
            out_path: The .jsonl file to write.
            label: The starting label.

        Raises:
            OSError: The socket is missing or the daemon refused the connection.
        """
        self.label = label
        self.counts: dict[str, int] = {}
        self.out = open(out_path, "w", encoding="utf-8")
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.lock = threading.Lock()
        self.thread = threading.Thread(target=self._read, daemon=True)

    def _read(self):
        """Background thread: write each incoming event with the current label."""
        for line in self.sock.makefile("r", encoding="utf-8"):
            try:
                event = json.loads(line)
            except json.JSONDecodeError:
                continue
            with self.lock:
                event["label"] = self.label
                self.counts[self.label] = self.counts.get(self.label, 0) + 1
                self.out.write(json.dumps(event) + "\n")

    def set_label(self, label: str):
        """Change the label for the events that follow.

        Args:
            label: "empty", "motion" or "none".
        """
        with self.lock:
            self.label = label
            self.out.flush()
        print(f"[{time.strftime('%H:%M:%S')}] label: {label}", flush=True)

    def status(self) -> str:
        """Summarise the recording so far.

        Returns:
            The current label and how many events each label has.
        """
        with self.lock:
            counts = ", ".join(f"{k} {v}" for k, v in sorted(self.counts.items())) or "none yet"
            return f"[{time.strftime('%H:%M:%S')}] label {self.label} | events recorded: {counts}"

    def close(self):
        """Disconnect from the daemon and close the file."""
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()
        self.thread.join(timeout=2)
        with self.lock:
            self.out.close()


def main():
    """Parse the command line, then record until q, Ctrl+C or the time limit."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--socket", default=EVENTS_SOCKET)
    parser.add_argument("--label", choices=list(KEYS.values()), help="record everything with this label")
    parser.add_argument("--minutes", type=float, help="stop after this long (with --label)")
    parser.add_argument("--out", help="output file (default: recordings/<date>-<time>.jsonl)")
    args = parser.parse_args()

    os.makedirs(RECORDINGS_DIR, exist_ok=True)
    out_path = args.out or os.path.join(RECORDINGS_DIR, time.strftime("%Y%m%d-%H%M%S") + ".jsonl")
    recorder = Recorder(args.socket, out_path, args.label or "none")
    recorder.thread.start()
    print(f"recording {args.socket} -> {out_path}")

    try:
        if args.label:
            end = time.time() + args.minutes * 60 if args.minutes else None
            while end is None or time.time() < end:
                time.sleep(5)
                print(recorder.status(), flush=True)
        else:
            print("type e (empty), m (motion) or n (none) + Enter to change the label; q + Enter to stop")
            recorder.set_label("none")
            for line in sys.stdin:
                key = line.strip().lower()
                if key == "q":
                    break
                if key in KEYS:
                    recorder.set_label(KEYS[key])
                else:
                    print(recorder.status(), flush=True)   # Enter on its own shows the counts
    except KeyboardInterrupt:
        pass
    finally:
        print(recorder.status())
        recorder.close()
        print(f"saved {out_path}")


if __name__ == "__main__":
    main()
