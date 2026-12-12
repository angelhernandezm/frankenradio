"""
Train MotionSNN on mock BLE windows.

    python train.py --samples 2000 --epochs 15
"""

import argparse
import os
import random

import numpy as np
import torch
from torch.utils.data import TensorDataset, DataLoader, random_split
import snntorch.functional as SF

from encoding import SpikeEncoder
from events import MockBleEnvironment, EMPTY, MOTION
from model import MotionSNN


def build_dataset(samples: int, encoder: SpikeEncoder, seed: int) -> TensorDataset:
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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, default=2000)
    parser.add_argument("--epochs", type=int, default=15)
    parser.add_argument("--batch-size", type=int, default=64)
    parser.add_argument("--lr", type=float, default=2e-3)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "models", "motion_snn.pt"))
    args = parser.parse_args()

    torch.manual_seed(args.seed)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    encoder = SpikeEncoder()
    dataset = build_dataset(args.samples, encoder, args.seed)

    train_size = int(0.8 * len(dataset))
    train_ds, val_ds = random_split(dataset, [train_size, len(dataset) - train_size],
                                    generator=torch.Generator().manual_seed(args.seed))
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
