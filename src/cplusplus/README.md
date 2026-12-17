# FrankenRadio C++ code

The C++ side of FrankenRadio is one program: **`frankenRadio_daemon`**, a Linux daemon that
owns the Bluetooth hardware. It talks to BlueZ (the Linux Bluetooth stack) over D-Bus and
offers two UNIX sockets, one for each of FrankenRadio's jobs:

| Socket | Used by | What goes through it |
|---|---|---|
| `/run/frankenRadio/frankenRadio_daemon.sock` | The web app ([`../python/WebApp`](../python/WebApp)) | Commands, one per connection: discovery, list devices, connect, GATT read/write, resolve device names |
| `/run/frankenRadio/frankenRadio_events.sock` | The spiking network and the web app ([`../python/snn`](../python/snn)) | A live stream of Bluetooth events, one JSON line per advertisement |

```
                       ┌──────────────────── frankenRadio_daemon ───────────────────┐
  BlueZ ◄── D-Bus ───► │ SocketServer   main thread   commands ◄─► web app          │
 (Bluetooth)           │ EventStreamer  own thread    events   ──► spiking network  │
                       └────────────────────────────────────────────────────────────┘
```

## How it works

- **`main.cpp`** starts the EventStreamer, then runs the SocketServer until Ctrl+C or a
  systemd stop. If the events socket can't be created, it says why and keeps running
  without the event stream.
- **SocketServer** (main thread) accepts one command per connection, runs it through
  `BluezClient`, and writes back one JSON reply. It installs its signal handlers with
  `sigaction` and no `SA_RESTART`, so a blocking `accept()` returns on Ctrl+C.
- **EventStreamer** (its own thread, with its own private D-Bus connection) subscribes to
  BlueZ's `InterfacesAdded` and `PropertiesChanged` signals and writes one line per device
  sighting or RSSI reading to every connected client:

  ```json
  {"t":1765512000.123,"dev":"a3f9c01b22de","event":"rssi","rssi":-67}
  ```

  `dev` is a salted hash of the device address. The salt changes every time the daemon
  starts, and raw MAC addresses never enter the stream.
- **Start discovery** sets BlueZ's `DuplicateData` filter, so every advertisement is
  reported, not only the first one from each device.
- **`cmd=resolve_devices`** turns hashed ids back into names and addresses, only over the
  local command socket. The web app uses it to name the devices behind a motion detection.

## Files

| File | What it does |
|---|---|
| `daemon/CMakeLists.txt` | CMake build (C++17, `libdbus-1`, threads) |
| `daemon/src/frankenRadio-daemon.service` | systemd unit: creates `/run/frankenRadio`, starts the daemon as root, and gives the command socket to the web app's group |
| `daemon/src/code/main.cpp` | Entry point: parses the socket paths, starts the event stream and the command server |
| `daemon/src/code/SocketServer.cpp`, `header/SocketServer.h` | The command socket: reads a command, dispatches it, writes the JSON reply |
| `daemon/src/code/EventStreamer.cpp`, `header/EventStreamer.h` | The events socket: BlueZ signals → hashed JSON lines |
| `daemon/src/code/BlueZClient.cpp`, `header/BluezClient.h` | BlueZ operations: discovery (with `DuplicateData`), list devices, connect, GATT read/write, resolve devices |
| `daemon/src/code/DbusCore.cpp`, `header/DbusCore.h` | D-Bus helpers: blocking method calls and reply parsing |
| `daemon/src/header/DBusConn.h` | The connection to the system D-Bus |
| `daemon/src/code/JsonHelper.cpp`, `header/JsonHelper.h` | Small JSON writers for the replies |
| `daemon/src/header/Constants.h` | D-Bus names, match rules, command names and messages |
| `daemon/src/header/Utils.h` | Helpers shared by the two socket servers (e.g. creating `/run/frankenRadio`) |

## Build and run

On the Raspberry Pi (or any Linux machine with BlueZ):

```bash
sudo apt install -y build-essential cmake pkg-config libdbus-1-dev bluez
cd daemon
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
sudo ./build/frankenRadio_daemon      # optional: [command socket] [events socket]
```

Running as a normal user (e.g. from CLion), installing the systemd service, the full
command list and testing without Bluetooth hardware are covered in the
[main README](../../README.md).

## License

MIT. See [LICENSE](../../LICENSE).
