# File: train.py
# Written by: Angel Hernandez
# Description: Trains the motion SNN on simulated windows, real recordings, or both
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
Train MotionSNN on simulated BLE windows, real recordings (record.py), or both.

    python train.py                                       # simulated room only
    python train.py --recordings recordings/              # your real room only
    python train.py --recordings recordings/ --samples 2000   # both

Simulated windows are split 80/20 at random. Real recordings are split in time order:
the last 20% of each recording is the validation set, so the model is checked on
minutes it never trained on, not on near-copies of its training windows.
"""

import argparse
import os
import random

import numpy as np
import torch
from torch.utils.data import ConcatDataset, TensorDataset, DataLoader, random_split
import snntorch.functional as SF

from encoding import SpikeEncoder
from events import MockBleEnvironment, EMPTY, MOTION, LABELS
from model import MotionSNN
from recordings import load_recording, recording_files


def build_dataset(samples: int, encoder: SpikeEncoder, seed: int) -> TensorDataset:
    """Encode simulated windows from 20 different rooms, half empty and half motion on average.

    Args:
        samples: Number of windows.
        encoder: The encoder.
        seed: Random seed.

    Returns:
        The windows (batch, time, inputs) and their labels.
    """
    rng = random.Random(seed)
    # Several rooms, so the model learns "motion" and not one room's layout
    rooms = [MockBleEnvironment(num_devices=rng.randint(4, 10), seed=seed + i) for i in range(20)]
    xs, ys = [], []

    for _ in range(samples):
        label = rng.choice([EMPTY, MOTION])
        encoder.reset()
        xs.append(encoder.encode(rng.choice(rooms).window(label, encoder.window), t0=0.0))
        ys.append(label)

    return TensorDataset(torch.from_numpy(np.stack(xs)), torch.tensor(ys))


def tensors(xs: list[np.ndarray], ys: list[int]) -> TensorDataset:
    """Pack encoded windows and labels into a dataset.

    Args:
        xs: Spike arrays, (time, inputs) each.
        ys: Labels.

    Returns:
        The dataset.
    """
    return TensorDataset(torch.from_numpy(np.stack(xs)), torch.tensor(ys))


def real_datasets(paths: list[str], encoder: SpikeEncoder) -> tuple[list[TensorDataset], list[TensorDataset]]:
    """Load recordings, splitting each one in time order: the first 80% to train, the rest to validate.

    Args:
        paths: Recording files or folders.
        encoder: The encoder.

    Returns:
        (training datasets, validation datasets), one of each per recording long enough to split.
    """
    train, val = [], []
    for path in recording_files(paths):
        xs, ys = load_recording(path, encoder)
        cut = int(0.8 * len(xs))
        counts = ", ".join(f"{LABELS[k]} {ys.count(k)}" for k in LABELS)
        print(f"{os.path.basename(path)}: {len(xs)} labelled windows ({counts})")
        if cut and cut < len(xs):
            train.append(tensors(xs[:cut], ys[:cut]))
            val.append(tensors(xs[cut:], ys[cut:]))
        elif xs:
            train.append(tensors(xs, ys))   # too short to split: train on all of it
    return train, val


def main():
    """Parse the command line, train, report validation accuracy each epoch and save the model."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, help="simulated windows (default: 2000, or 0 with --recordings)")
    parser.add_argument("--recordings", nargs="+", help="recording files or folders from record.py")
    parser.add_argument("--epochs", type=int, default=15)
    parser.add_argument("--batch-size", type=int, default=64)
    parser.add_argument("--lr", type=float, default=2e-3)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "models", "motion_snn.pt"))
    args = parser.parse_args()

    torch.manual_seed(args.seed)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    encoder = SpikeEncoder()
    samples = args.samples if args.samples is not None else (0 if args.recordings else 2000)
    train_parts, val_parts = real_datasets(args.recordings, encoder) if args.recordings else ([], [])

    if samples:
        simulated = build_dataset(samples, encoder, args.seed)
        train_size = int(0.8 * samples)
        sim_train, sim_val = random_split(simulated, [train_size, samples - train_size],
                                          generator=torch.Generator().manual_seed(args.seed))
        train_parts.append(sim_train)
        val_parts.append(sim_val)

    if not train_parts or not val_parts:
        raise SystemExit("not enough labelled windows to train and validate; record for longer")
    train_ds, val_ds = ConcatDataset(train_parts), ConcatDataset(val_parts)
    print(f"training on {len(train_ds)} windows, validating on {len(val_ds)}")
    train_loader = DataLoader(train_ds, batch_size=args.batch_size, shuffle=True)
    val_loader = DataLoader(val_ds, batch_size=args.batch_size, shuffle=False)

    model = MotionSNN(encoder.num_inputs).to(device)
    optimizer = torch.optim.Adam(model.parameters(), lr=args.lr)
    loss_fn = SF.ce_rate_loss()

    for epoch in range(args.epochs):
        model.train()
        train_loss = 0.0
        for xb, yb in train_loader:
            xb, yb = xb.permute(1, 0, 2).to(device), yb.to(device)  # (batch, time, in) -> (time, batch, in)
            spikes = model(xb)
            loss = loss_fn(spikes, yb)
            optimizer.zero_grad()
            loss.backward()
            optimizer.step()
            train_loss += loss.item() * yb.size(0)

        model.eval()
        val_loss, correct = 0.0, 0
        with torch.no_grad():
            for xb, yb in val_loader:
                xb, yb = xb.permute(1, 0, 2).to(device), yb.to(device)
                spikes = model(xb)
                val_loss += loss_fn(spikes, yb).item() * yb.size(0)
                correct += (MotionSNN.predict(spikes) == yb).sum().item()

        print(f"epoch {epoch:2d}: train_loss {train_loss / len(train_ds):.4f} | "
              f"val_loss {val_loss / len(val_ds):.4f} | val_acc {correct / len(val_ds):.3f}")

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    torch.save({"state_dict": model.state_dict(), "encoder": encoder.config()}, args.out)
    print(f"saved model to {args.out}")


if __name__ == "__main__":
    main()
