# FrankenRadio SNN: motion sensing from Bluetooth

A spiking neural network that detects people moving in a room from Bluetooth
Low Energy traffic alone. Bodies absorb 2.4 GHz signals, so when someone walks
between the Pi and a fixed device (TV, speaker, fridge) that device's RSSI dips.
The FrankenRadio daemon already hears those advertisements through BlueZ and
streams them; this module turns them into spikes and classifies each 5-second
window as `empty` or `motion`, locally on the Pi.

```
BlueZ ─► daemon ─► events socket ─► spike encoding ─► spiking network ─► empty | motion
                  (JSON lines)       (encoding.py)    (PyTorch or ONNX)
```

You can watch it work in two ways: from the terminal with `infer.py`, or in the
FrankenRadio **web app**, whose **Room activity** panel runs the same ONNX model on the live
event stream (see [Watch it in the web app](#watch-it-in-the-web-app)).

## Train on the PC, run on the Pi

| Where | What runs | Needs |
|---|---|---|
| PC | `train.py` → `models/motion_snn.pt`, then `export_onnx.py` → `models/motion_snn.onnx` | `requirements.txt` (PyTorch, snnTorch, ONNX) |
| Pi | `infer.py --backend onnx` on the live event stream | `requirements-pi.txt` (ONNX Runtime and NumPy only, no PyTorch) |

`infer.py --backend torch` still works anywhere PyTorch is installed.

## Files

| File | What it does |
|---|---|
| `events.py` | `Event` type, MAC hashing, and `MockBleEnvironment`, a simulated room used for training until real data exists |
| `encoding.py` | `SpikeEncoder`: events → spike array `(time_steps, inputs)`, in NumPy |
| `model.py` | `MotionSNN`: two layers of Leaky Integrate-and-Fire neurons (snnTorch) |
| `record.py` | Records the live event stream on the Pi, labelled `empty` or `motion` as you go, into `recordings/` |
| `recordings.py` | Turns recordings into labelled 5-second training windows |
| `train.py` | Trains on simulated data, your recordings, or both, and saves `models/motion_snn.pt` |
| `export_onnx.py` | Exports the trained network to `models/motion_snn.onnx`, and checks it fires exactly like the original |
| `infer.py` | Runs the model, with PyTorch or ONNX Runtime, on the simulated room or on the daemon's live event stream (the web app's Room activity panel uses it too) |
| `fake_bluez.py` | Stands in for BlueZ on a private D-Bus, to test the daemon and the SNN without Bluetooth hardware (Linux) |

## 1. Train and export (PC)

```bash
python -m venv .venv
source .venv/bin/activate              # Windows: .venv\Scripts\Activate.ps1
pip install -r requirements.txt

python train.py                        # ~15 s on a laptop CPU, validation accuracy ~0.93
python export_onnx.py                  # writes models/motion_snn.onnx (~120 KB)
python infer.py --source mock --backend onnx --windows 200    # ~95% on the simulated room
```

## 2. Run it live (Pi)

```bash
python3 -m venv .venv && source .venv/bin/activate
pip install -r requirements-pi.txt     # needs a 64-bit OS (uname -m prints aarch64)
```

A trained model (`models/motion_snn.onnx`, trained on the simulator) is in the repository,
so a fresh clone works straight away. After retraining on the PC, copy the new one over, e.g.
`scp models/motion_snn.onnx <user>@<pi-ip>:~/frankenradio/src/python/snn/models/`.
Then, with the daemon running and discovery started from the web app:

```bash
python infer.py --source socket --backend onnx
```

Each 5-second window prints one line:

```
t=  1765512552.9  events=  89  spikes=[10, 36]  -> motion
```

- `events`: Bluetooth readings in that window
- `spikes=[empty, motion]`: how often each output neuron fired; the one that fired most is the prediction

The web app shows the same predictions in its **Room activity** panel (see below).

## Watch it in the web app

The FrankenRadio web app ([`../WebApp`](../WebApp), described in the
[Python README](../README.md)) runs this model for you, so you don't need `infer.py` running
in a terminal. When it starts, a background thread loads `models/motion_snn.onnx` with
`infer.load_onnx`, reads the daemon's event stream with `infer.socket_windows`, encodes each
5-second window with `SpikeEncoder`, and keeps the result. The page at `http://<pi-ip>:5000`
polls it every 2 seconds and shows:

| Part of the page | What it shows |
|---|---|
| **Room activity** | *Room is still* or *Motion detected*, plus the window's Bluetooth readings and output spikes, e.g. "314 Bluetooth readings in the last window · output spikes: empty 0, motion 50" |
| Timeline | The last minute, one coloured square per 5-second window, oldest on the left |
| **Devices behind the motion** | For each motion window, the names of the devices whose RSSI left their baseline (`SpikeEncoder.last_deviations`), resolved by the daemon over its local command socket |

To use it on the Pi:

```bash
cd ../WebApp
pip install -r requirements.txt        # flask, flask-cors, numpy, onnxruntime
python app.py                          # then open http://<pi-ip>:5000 and Start Discovery
```

If `numpy`, `onnxruntime` or the model are missing, the panel says what's missing and the
rest of the page works as usual. After retraining, copy the new `motion_snn.onnx` into
`models/` and restart the web app to load it.

## 3. Record your room and retrain

The model starts out trained on the simulator. To teach it your room, record the live
event stream on the Pi while you note what is happening. With the daemon running and
discovery started:

```bash
python record.py
```

Then type a letter and Enter whenever the situation changes:

| Key | Label | When |
|---|---|---|
| `e` | empty | Nobody moving: leave the room, or sit still |
| `m` | motion | Walk around, crossing between the Pi and the devices near it |
| `n` | none | Anything in between (walking back to the keyboard); not used for training |
| `q` | | Stop and save |

Pressing Enter on its own shows how many events each label has. Alternatively, record one
label for a fixed time, with no typing: `python record.py --label empty --minutes 10`.

Aim for at least 10 minutes of each label, in blocks of a few minutes, ideally over more
than one session (different times of day, doors open or closed). Recordings go to
`recordings/<date>-<time>.jsonl`, which git ignores.

Copy `recordings/` to the PC, then:

```bash
python train.py --recordings recordings/                  # your room only
python train.py --recordings recordings/ --samples 2000   # your room plus the simulator
python export_onnx.py                                     # new motion_snn.onnx for the Pi
```

`train.py` uses only 5-second windows where every event has the same label (`empty` or
`motion`), and validates on **the last 20% of each recording**: minutes the model never
trained on. A random split would put near-identical neighbouring windows in both sets and
make the accuracy look better than it is. Copy the new `motion_snn.onnx` to the Pi and
restart the web app.

As a check, practice recordings made from the simulator (12 minutes each, about 370
labelled windows in total) trained to about 88% validation accuracy, so expect the
accuracy to rise with more recording time.

## How the ONNX model is built

snnTorch's Leaky neurons are custom PyTorch code, so `export_onnx.py` writes them out in
plain tensor operations with the same weights (reset by subtraction, threshold 1):

```
reset = mem > threshold                        # fired on the previous step
mem   = beta * mem + input - reset * threshold
spike = mem > threshold
```

The 50-step time loop is unrolled into the graph, and the batch size stays dynamic. The
encoder settings are saved inside the ONNX file, so `infer.py` needs nothing else. Before
saving, the script checks that the rewritten network gives **exactly** the same spikes as
the snnTorch one on 200 windows, and that ONNX Runtime gives exactly the same as PyTorch.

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

## The event stream

The daemon writes one JSON object per line to `/run/frankenRadio/frankenRadio_events.sock`:

```json
{"t":1765512000.123,"dev":"a3f9c01b22de","event":"rssi","rssi":-67}
```

`t` is seconds since the epoch, `dev` a salted hash of the device address, `event` is
`added` or `rssi`, and `rssi` is in dBm. See the [main README](../../../README.md) for how
the daemon produces it.

## Testing without Bluetooth hardware

```bash
pip install dbus-fast
export DBUS_SYSTEM_BUS_ADDRESS=$(dbus-daemon --session --fork --print-address)
python fake_bluez.py &
../../cplusplus/daemon/build/frankenRadio_daemon /tmp/fr/cmd.sock /tmp/fr/events.sock &
```

Start discovery through the command socket (see the main README), then run
`python infer.py --source socket --backend onnx --socket /tmp/fr/events.sock`.
`fake_bluez.py` prints which windows it played as `empty` and `motion`, and publishes its
room devices with names. In testing, the real daemon, the event stream and the ONNX model
classified 7 of 7 windows correctly, and the web app named the devices behind every
motion window.

## Privacy

This sees your neighbours' devices too. The daemon never streams raw MAC addresses, only
a salted hash that changes every time it starts, and only per-slot spike patterns reach
the model. Don't publish raw captures: `recordings/` is git-ignored for that reason.
Phones also rotate their MAC addresses every few minutes, so think of a "device" as
something short-lived, not as a person.

The web app does show device names, in its "Devices behind the motion" box: after each
motion window it asks the daemon, over the local command socket, to turn the ids in
`SpikeEncoder.last_deviations` (the devices whose RSSI left their baseline) back into
names. Names never enter the event stream, the recordings or the model.

## Limitations and next steps

Until it is retrained on recordings, the model knows only the simulator, so the 95%
figure describes the simulator, not a real room. Next:

1. Record your room with `record.py` and retrain (see above).
2. Compare with a simple baseline, such as a threshold on the "below" spike count.
3. BlueZ only reports an RSSI change when the value actually changes, so the "advert"
   neurons may fire less often than in the simulator. Real data will show how much that matters.

## License

MIT. See [LICENSE](../../../LICENSE).
