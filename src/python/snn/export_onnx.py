"""
Export the trained MotionSNN to ONNX, so the Pi can run it with ONNX Runtime instead of PyTorch.

    python export_onnx.py          # models/motion_snn.pt -> models/motion_snn.onnx

snnTorch's Leaky neurons are rewritten here in plain tensor operations (same weights, same
maths), and the time loop is unrolled over the encoder's 50 steps. Before saving, the script
checks that the rewritten network produces exactly the same spikes as the snnTorch one, and
that ONNX Runtime matches PyTorch.
"""

import argparse
import json
import os
import random

import numpy as np
import onnx
import onnxruntime as ort
import torch
import torch.nn as nn

from encoding import SpikeEncoder
from events import MockBleEnvironment, LABELS
from model import MotionSNN

MODELS_DIR = os.path.join(os.path.dirname(__file__), "models")


class PlainLIF(nn.Module):
    """One snnTorch Leaky layer (defaults: reset by subtraction) as ordinary tensor maths.

    Per time step:
        reset = mem > threshold            (the neuron fired on the previous step)
        mem   = beta * mem + input - reset * threshold
        spike = mem > threshold
    """

    def __init__(self, lif):
        super().__init__()
        self.register_buffer("beta", lif.beta.detach().clone().clamp(0, 1))
        self.register_buffer("threshold", lif.threshold.detach().clone())

    def forward(self, current, mem):
        reset = (mem - self.threshold > 0).float()
        mem = self.beta * mem + current - reset * self.threshold
        return (mem - self.threshold > 0).float(), mem


class ExportableSNN(nn.Module):
    def __init__(self, model: MotionSNN):
        super().__init__()
        self.fc1, self.fc2 = model.fc1, model.fc2
        self.lif1, self.lif2 = PlainLIF(model.lif1), PlainLIF(model.lif2)

    def forward(self, x):
        """x: (time, batch, inputs) -> output spikes (time, batch, outputs)"""
        out = []
        mem1 = mem2 = None
        for step in x:  # unrolled for the fixed number of time steps when exported
            cur1 = self.fc1(step)
            mem1 = torch.zeros_like(cur1) if mem1 is None else mem1
            spk1, mem1 = self.lif1(cur1, mem1)
            cur2 = self.fc2(spk1)
            mem2 = torch.zeros_like(cur2) if mem2 is None else mem2
            spk2, mem2 = self.lif2(cur2, mem2)
            out.append(spk2)
        return torch.stack(out)


def sample_inputs(encoder: SpikeEncoder, count: int, seed: int) -> torch.Tensor:
    rng = random.Random(seed)
    rooms = [MockBleEnvironment(num_devices=rng.randint(4, 10), seed=seed + i) for i in range(10)]
    xs = []
    for _ in range(count):
        encoder.reset()
        xs.append(encoder.encode(rng.choice(rooms).window(rng.choice(list(LABELS)), encoder.window), 0.0))
    return torch.from_numpy(np.stack(xs)).permute(1, 0, 2)  # (time, batch, inputs)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", default=os.path.join(MODELS_DIR, "motion_snn.pt"))
    parser.add_argument("--out", default=os.path.join(MODELS_DIR, "motion_snn.onnx"))
    args = parser.parse_args()

    checkpoint = torch.load(args.model, map_location="cpu")
    encoder = SpikeEncoder(**checkpoint["encoder"])
    model = MotionSNN(encoder.num_inputs)
    model.load_state_dict(checkpoint["state_dict"])
    model.eval()
    exportable = ExportableSNN(model).eval()

    # 1. The rewritten neurons must fire exactly like snnTorch's
    x = sample_inputs(encoder, 200, seed=123)
    with torch.no_grad():
        reference, rewritten = model(x), exportable(x)
    if not torch.equal(reference, rewritten):
        raise SystemExit("rewritten network does not match snnTorch; not exporting")
    print(f"rewritten neurons match snnTorch exactly ({int(reference.sum())} output spikes over 200 windows)")

    # 2. Export, with the batch size left dynamic and the encoder settings stored in the file
    torch.onnx.export(exportable, (x[:, :1],), args.out, input_names=["spikes_in"], output_names=["spikes_out"],
                      dynamic_axes={"spikes_in": {1: "batch"}, "spikes_out": {1: "batch"}}, dynamo=False)
    proto = onnx.load(args.out)
    for key, value in {"encoder": json.dumps(encoder.config()), "labels": json.dumps(LABELS)}.items():
        entry = proto.metadata_props.add()
        entry.key, entry.value = key, value
    onnx.save(proto, args.out)

    # 3. ONNX Runtime must give the same spikes as PyTorch
    session = ort.InferenceSession(args.out, providers=["CPUExecutionProvider"])
    onnx_out = session.run(None, {"spikes_in": x.numpy()})[0]
    if not np.array_equal(onnx_out, reference.numpy()):
        raise SystemExit("ONNX Runtime output differs from PyTorch")
    print(f"ONNX Runtime matches PyTorch exactly; saved {args.out} ({os.path.getsize(args.out) / 1e3:.0f} KB)")


if __name__ == "__main__":
    main()
