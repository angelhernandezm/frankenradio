# File: model.py
# Written by: Angel Hernandez
# Description: MotionSNN: two layers of Leaky Integrate-and-Fire neurons (snnTorch)
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
A small spiking network: two fully connected layers of Leaky Integrate-and-Fire neurons.
The predicted class is the output neuron that spikes the most over the window.
"""

import torch
import torch.nn as nn
import snntorch as snn
from snntorch import surrogate


class MotionSNN(nn.Module):
    """Two fully connected layers of Leaky Integrate-and-Fire neurons; the output neuron that
    fires most over a window is the prediction (0 = empty, 1 = motion).
    """
    def __init__(self, num_inputs: int, num_hidden: int = 64, num_outputs: int = 2, beta: float = 0.9):
        """Create the network.

        Args:
            num_inputs: Input neurons (from the encoder).
            num_hidden: Hidden LIF neurons.
            num_outputs: Output neurons, one per class.
            beta: Membrane decay per time step (0..1).
        """
        super().__init__()
        grad = surrogate.fast_sigmoid()
        self.fc1 = nn.Linear(num_inputs, num_hidden)
        self.lif1 = snn.Leaky(beta=beta, spike_grad=grad)
        self.fc2 = nn.Linear(num_hidden, num_outputs)
        self.lif2 = snn.Leaky(beta=beta, spike_grad=grad)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        """Run the network over every time step of a window.

        Args:
            x: Input spikes, (time, batch, inputs).

        Returns:
            Output spikes, (time, batch, outputs).
        """
        mem1 = self.lif1.init_leaky()
        mem2 = self.lif2.init_leaky()
        out = []

        for step in x:
            spk1, mem1 = self.lif1(self.fc1(step), mem1)
            spk2, mem2 = self.lif2(self.fc2(spk1), mem2)
            out.append(spk2)

        return torch.stack(out)

    @staticmethod
    def predict(spikes: torch.Tensor) -> torch.Tensor:
        """Pick the class whose output neuron fired most.

        Args:
            spikes: Output spikes, (time, batch, outputs).

        Returns:
            Predicted class per batch item.
        """
        return spikes.sum(dim=0).argmax(dim=1)
