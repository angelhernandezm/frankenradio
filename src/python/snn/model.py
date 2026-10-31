"""
A small spiking network: two fully connected layers of Leaky Integrate-and-Fire neurons.
The predicted class is the output neuron that spikes the most over the window.
"""

import torch
import torch.nn as nn
import snntorch as snn
from snntorch import surrogate


class MotionSNN(nn.Module):
    def __init__(self, num_inputs: int, num_hidden: int = 64, num_outputs: int = 2, beta: float = 0.9):
        super().__init__()
        grad = surrogate.fast_sigmoid()
        self.fc1 = nn.Linear(num_inputs, num_hidden)
        self.lif1 = snn.Leaky(beta=beta, spike_grad=grad)
        self.fc2 = nn.Linear(num_hidden, num_outputs)
        self.lif2 = snn.Leaky(beta=beta, spike_grad=grad)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        """x: (time, batch, inputs) -> output spikes (time, batch, outputs)"""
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
        return spikes.sum(dim=0).argmax(dim=1)
