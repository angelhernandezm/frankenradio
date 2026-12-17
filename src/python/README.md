# FrankenRadio Python code

The Python side of FrankenRadio has two projects. Both talk to the C++ daemon
([`../cplusplus`](../cplusplus)) through its UNIX sockets, and both run on the Raspberry Pi.

| Folder | What it is |
|---|---|
| [`WebApp/`](WebApp) | A Flask web page to control Bluetooth through the daemon, with a live **Room activity** panel |
| [`snn/`](snn) | A spiking neural network that detects people moving in a room from Bluetooth signal strength: training, ONNX export, recording and live inference ([README](snn/README.md)) |

```
browser ◄──► WebApp (Flask) ──► frankenRadio_daemon.sock ──► daemon ──► BlueZ
                    ▲
                    └── snn model (ONNX) ◄── frankenRadio_events.sock ◄── daemon
```

## WebApp

`WebApp/app.py` serves one page at `http://<pi-ip>:5000` with two parts:

1. **Bluetooth controls.** Pick a daemon command (Ping, Start/Stop Discovery, List Devices,
   Connect, GATT Read, GATT Write) and send it. The page posts it to `/api/daemon`, and the
   app forwards it to the daemon's command socket and shows the JSON reply.
2. **Room activity.** A background thread reads the daemon's event stream, runs the spiking
   network's ONNX model (`../snn/models/motion_snn.onnx`) on every 5-second window, and
   keeps the results. The page polls `/api/motion` every 2 seconds and shows:
   - *Room is still* or *Motion detected*, with the number of Bluetooth readings and the
     output spikes for the last window;
   - a one-minute timeline, one coloured square per window;
   - **Devices behind the motion**: for each motion window, the names of the devices whose
     signal changed. The event stream only carries hashed ids, so the app asks the daemon
     to resolve them over the local command socket.

If `numpy`, `onnxruntime` or the model are missing, the panel says what's missing and the
Bluetooth controls work as usual. Flask runs **without debug mode**: the app listens on
`0.0.0.0`, and Flask's debugger would let anyone on the network run code on the Pi.

| File | What it does |
|---|---|
| `app.py` | The Flask app: page, `/api/daemon`, `/api/motion`, the motion-monitor thread |
| `templates/index.html` | The page: command picker, output, Room activity panel, devices box |
| `static/style.css` | Styles, including the timeline squares |
| `requirements.txt` | `flask`, `flask-cors`, and `numpy` + `onnxruntime` for the Room activity panel |

### Run it

With the daemon running (see the [main README](../../README.md)):

```bash
cd WebApp
python3 -m venv venv && source venv/bin/activate
pip install -r requirements.txt
python app.py
```

Then open `http://<pi-ip>:5000` (`hostname -I` shows the address) and **Start Discovery**.
When run directly, `app.py` also creates `venv/` and installs Flask itself if needed, since
Raspberry Pi OS refuses pip installs into the system Python (PEP 668). Under PyCharm's
debugger that step is skipped and PyCharm's interpreter is used.

If the daemon runs as root, let your user reach the command socket first:
`sudo chmod 666 /run/frankenRadio/frankenRadio_daemon.sock`.

## snn

Everything about the spiking network lives in [`snn/README.md`](snn/README.md): how
Bluetooth events become spikes, training on the PC, the ONNX model the Pi runs, recording
your own room to retrain it, and testing without Bluetooth hardware.

## License

MIT. See [LICENSE](../../LICENSE).
