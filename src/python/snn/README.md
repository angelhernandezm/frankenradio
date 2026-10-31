# FrankenRadio SNN: motion sensing from Bluetooth

A spiking neural network that detects people moving in a room from Bluetooth
Low Energy traffic alone. Bodies absorb 2.4 GHz signals, so when someone walks
between the Pi and a fixed device (TV, speaker, fridge) that device's RSSI dips.
The Pi already hears those advertisements through BlueZ; this module turns them
into spikes and classifies each 5-second window as `empty` or `motion`.

```
BlueZ / D-Bus events ─► spike encoding ─► spiking network (snnTorch) ─► empty | motion
```

## Files

| File | What it does |
|---|---|
| `events.py` | `Event` type, MAC hashing, and `MockBleEnvironment`, a simulated room used until real data exists |
| `encoding.py` | `SpikeEncoder`: events → spike tensor `(time_steps, inputs)` |
| `model.py` | `MotionSNN`: two layers of Leaky Integrate-and-Fire neurons |
| `train.py` | Trains on mock data (80/20 train/validation split) and saves `models/motion_snn.pt` |
| `infer.py` | Runs the trained model on the mock room or on the daemon's event socket |

## Setup

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
```

On the Raspberry Pi, PyTorch needs a 64-bit OS. Training is quicker on a PC:
train there and copy `models/motion_snn.pt` to the Pi.

## Run

```bash
python train.py                   # ~15 s on a laptop CPU
python infer.py --source mock     # prints each window's prediction and the accuracy
```

## Spike encoding

Each device is mapped by its hashed address to one of 16 slots, with three
input neurons per slot (48 inputs in total), over 50 time steps of 100 ms:

| Neuron | Spikes when |
|---|---|
| advert | an advertisement arrives |
| above | RSSI is ≥ 3 dB above the device's running baseline |
| below | RSSI is ≥ 3 dB below the baseline |

The baseline is a running average per device. An earlier version compared each
reading with the previous one, and normal ±1 dB noise produced so many false
spikes that validation accuracy stopped at about 79%. Using the baseline raised
it to about 95%.

## Connecting to the daemon (next step)

`infer.py --source socket` reads one JSON object per line from a UNIX socket
(default `/run/frankenRadio/events.sock`):

```json
{"t": 1730271234.512, "dev": "a3f9c01b22de", "event": "rssi", "rssi": -67}
```

- `t`: seconds (float); `dev`: hashed device address; `event`: `added` or `rssi`; `rssi`: dBm.

The C++ daemon does not emit this stream yet. It needs to:

1. Subscribe to BlueZ signals with `dbus_bus_add_match` (`InterfacesAdded` and
   `PropertiesChanged` on `org.bluez.Device1`) while discovery is running.
2. Read the `RSSI` property (currently only `Address` and `Name` are read), and
   keep devices that have no name: most BLE advertisers don't broadcast one.
3. Run the D-Bus dispatch loop on its own thread (the command socket's
   `accept()` blocks) and write events to the events socket.

## Privacy

This sees your neighbours' devices too. Addresses are hashed before they are
used, and only per-slot spike patterns reach the model. Don't publish raw
captures. Phones also rotate their MAC addresses every few minutes, so think of
a "device" as something short-lived, not as a person.

## Limitations

The model is trained only on simulated data, so the 95% figure describes the
simulator, not a real room. The next step is to record real windows on the Pi
(noting when someone walks through), retrain, and compare with a simple
baseline such as a threshold on the "below" spike count.
