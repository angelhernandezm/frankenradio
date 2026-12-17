# FrankenRadio

A Frankenstein-like radio: parts that were never designed to work together (Linux daemons,
BlueZ, D-Bus, C++ hardware control, a Python web app, UNIX sockets and a spiking neural
network) assembled into one working system on a Raspberry Pi.

FrankenRadio has two jobs:

1. **Radio and Bluetooth control** (in progress): discover, connect to and talk to Bluetooth
   devices from a web page, as the base for a low-cost radio for underserved communities.
2. **A live Bluetooth event feed for local AI**: the daemon streams every Bluetooth
   advertisement it hears, and a spiking neural network on the same Pi uses the changes in
   signal strength to detect people moving in the room. No camera, no cloud.

Both share one daemon, which owns the Bluetooth hardware, and each use has its own socket,
so neither gets in the other's way.

```
                       ┌──────────────────── C++ daemon (root) ─────────────────────┐
  BlueZ ◄── D-Bus ───► │ SocketServer   main thread   requests ◄─► web app (Flask)  │ ◄── browser
 (Bluetooth)           │ EventStreamer  own thread    events   ──► spiking network  │
                       └────────────────────────────────────────────────────────────┘
          /run/frankenRadio/frankenRadio_daemon.sock   (commands, request/response)
          /run/frankenRadio/frankenRadio_events.sock   (events, one JSON line each)
```

## Repository layout

| Path | What it is |
|---|---|
| `src/cplusplus/daemon/` | The daemon: BlueZ over D-Bus, the command socket, the event stream, the systemd unit ([README](src/cplusplus/README.md)) |
| `src/python/WebApp/` | Flask web app: Bluetooth controls through the daemon, and the live Room activity panel ([README](src/python/README.md)) |
| `src/python/snn/` | Spiking neural network for motion sensing: training, ONNX export, live inference ([README](src/python/snn/README.md)) |

## Build and run on the Raspberry Pi

### 1. Build the daemon

```bash
sudo apt install -y build-essential cmake pkg-config libdbus-1-dev bluez
cd src/cplusplus/daemon
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### 2. Run it

```bash
sudo systemctl start bluetooth
sudo ./build/frankenRadio_daemon
```

The daemon creates `/run/frankenRadio/` and both sockets, and logs every request and every
event-stream client to the terminal. Ctrl+C stops it and removes the sockets. Optional
arguments: `frankenRadio_daemon [command socket] [events socket]`. Without the second one,
the events socket goes in the same folder as the command socket. If the events socket can't
be created, the daemon prints why and keeps running without the event stream.

**Running without root (e.g. from CLion):** only root can create folders in `/run`, and
`/run` is emptied at every reboot. Otherwise the daemon stops with
`can't create /run/frankenRadio (Permission denied)`. Give your user the folder now:

```bash
sudo install -d -o "$USER" -g "$USER" /run/frankenRadio
```

and have systemd recreate it for your user at every boot, so you only do this once:

```bash
echo "d /run/frankenRadio 0755 $USER $USER -" | sudo tee /etc/tmpfiles.d/frankenradio.conf
sudo systemd-tmpfiles --create /etc/tmpfiles.d/frankenradio.conf
ls -ld /run/frankenRadio        # your user should be the owner
```

Your user also needs permission to use Bluetooth over D-Bus; on Raspberry Pi OS that means
being in the `bluetooth` group (`groups` lists yours).

### 3. Run the web app (second terminal)

If the daemon runs as root (e.g. with `sudo`), let your user reach the command socket first
with `sudo chmod 666 /run/frankenRadio/frankenRadio_daemon.sock`. Not needed when the daemon
runs as your user.

```bash
cd src/python/WebApp
python3 -m venv venv && source venv/bin/activate
pip install -r requirements.txt
python app.py
```

Open `http://<pi-ip>:5000` (`hostname -I` shows the address), then **Start Discovery**,
**List Devices** and **Connect**.

The page's **Room activity** panel shows the spiking network's live prediction ("Room is
still" or "Motion detected") and a one-minute timeline, updated every 5 seconds while
discovery runs. It needs `numpy` and `onnxruntime` (in `requirements.txt`) and the model at
`src/python/snn/models/motion_snn.onnx`; without them, the panel says what's missing and
the rest of the page works as usual.

Below it, the **Devices behind the motion** box adds a line for every window predicted as
motion, with the names of the devices whose signal changed in that window, e.g.
`07:42:13  motion  Living Room TV, Kitchen Speaker (+2 unnamed)`. Most Bluetooth
advertisers broadcast no name, so they are counted as unnamed. The box scrolls, keeps the
last 200 motion windows, and follows new lines unless you scroll up to read older ones.

Flask runs without debug mode, since its debugger on `0.0.0.0` would let anyone on the
network run code on the Pi.

### 4. Watch the event stream, or run the SNN on it (third terminal)

With discovery running:

```bash
socat - UNIX-CONNECT:/run/frankenRadio/frankenRadio_events.sock     # raw events
python src/python/snn/infer.py --source socket --backend onnx       # live predictions
```

See the [SNN README](src/python/snn/README.md) for recording your room, training and the ONNX model.

### 5. Install as a service (optional)

```bash
sudo cp build/frankenRadio_daemon /usr/local/bin/
sudo cp src/frankenRadio-daemon.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now frankenRadio-daemon
```

The unit gives the command socket to the `www-data` group; change that to the user the
web app runs as.

## Socket protocols

**Command socket** (`frankenRadio_daemon.sock`): connect, send one command, close the write
side, read one JSON reply.

| Command | Reply |
|---|---|
| `cmd=ping` | `{"status":"pong"}` |
| `cmd=start_discovery` / `cmd=stop_discovery` | `{"status":"ok"}` |
| `cmd=list_devices` | Devices that have a name: `[{"path":"/org/bluez/hci0/dev_…","address":"…","name":"…"}, …]` |
| `cmd=resolve_devices ids=<id>,<id>…` | Names for event-stream ids: `[{"dev":"<id>","address":"…","name":"…"}, …]` (empty name and address for devices BlueZ has forgotten) |
| `cmd=connect path=<device path>` | `{"status":"ok"}` |
| `cmd=gatt_read char_path=<path>` | `{"value_hex":"…"}` |
| `cmd=gatt_write char_path=<path> hex=<bytes>` | `{"status":"ok"}` |

**Events socket** (`frankenRadio_events.sock`): connect and read; the daemon writes one JSON
object per line while discovery is running, to every connected client:

```json
{"t":1765512000.123,"dev":"a3f9c01b22de","event":"rssi","rssi":-67}
```

| Field | Meaning |
|---|---|
| `t` | Time the daemon received it, in seconds since the Unix epoch |
| `dev` | Salted hash of the device address. The raw MAC is never streamed, and the salt changes every time the daemon starts |
| `event` | `added` (BlueZ saw the device for the first time) or `rssi` (a new signal-strength reading) |
| `rssi` | Signal strength in dBm |

Start discovery sets BlueZ's `DuplicateData` discovery filter, so BlueZ reports every
advertisement rather than only the first one from each device.

## Testing without Bluetooth hardware

`src/python/snn/fake_bluez.py` stands in for BlueZ on a private D-Bus (Linux only), and
plays a simulated room as real BlueZ signals, so the whole chain can run on any Linux machine:

```bash
pip install dbus-fast
export DBUS_SYSTEM_BUS_ADDRESS=$(dbus-daemon --session --fork --print-address)
cd src/python/snn && python fake_bluez.py &
../../cplusplus/daemon/build/frankenRadio_daemon /tmp/fr/cmd.sock /tmp/fr/events.sock &
python -c "import socket; s=socket.socket(socket.AF_UNIX); s.connect('/tmp/fr/cmd.sock'); s.sendall(b'cmd=start_discovery'); s.shutdown(socket.SHUT_WR); print(s.recv(100))"
python infer.py --source socket --backend onnx --socket /tmp/fr/events.sock
```

`fake_bluez.py` prints which windows are `empty` and which are `motion`, to compare with
the predictions. It also publishes its room devices with names (Living Room TV, Kitchen
Speaker, ...), so `list_devices`, `resolve_devices` and the web app's devices box can be
tested too. Run the web app against these sockets by pointing `SOCKET_PATH` in `app.py`
at `/tmp/fr/cmd.sock`, or run the daemon with the default `/run/frankenRadio` paths.

## Privacy

The daemon hears your neighbours' devices too. The event stream, and so the recordings and
the model, only ever see a salted hash of each device address, and the salt changes every
time the daemon starts. Device names reach the web page only through the local command
socket (`resolve_devices`), for the devices behind a motion window, and are never written to
recordings. `recordings/` is git-ignored; don't publish raw captures.

## Code documentation

Every source file starts with a header (file, author, description, license). C++ functions
and classes are documented with XML comments (`/// <summary>`, `<param>`, `<returns>`,
`<exception>`), Python functions and classes with docstrings (`Args:`, `Returns:`,
`Raises:`), and the page's JavaScript with JSDoc.

## Status

- Done: Bluetooth discovery, connect and GATT from the web app; the event stream; the
  motion SNN with an ONNX version for the Pi; live predictions in the web app, with the
  names of the devices behind each motion; a recorder for labelled data from a real room.
- Running on a Raspberry Pi with real Bluetooth, with the model still trained on the
  simulated room.
- Next: record a real room and retrain on it; the radio itself.

## License

MIT. See [LICENSE](LICENSE). Copyright (c) 2025-2026 Angel Hernandez.
