# File: app.py
# Written by: Angel Hernandez
# Description: FrankenRadio web app (Flask): Bluetooth controls through the daemon, and live motion predictions
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

import json
import sys
import subprocess
import socket
import os
import threading
import time

# Required to use the right VENV
VENV_PATH = os.path.join(os.path.dirname(__file__), "venv")
PYTHON = os.path.join(VENV_PATH, "bin", "python")
PIP = os.path.join(VENV_PATH, "bin", "pip")

# Adding this because it fails on Raspbian since it enforces PEP 668 - https://peps.python.org/pep-0668/
# This ensures Python code to run on Ubuntu and Raspbian without any issues. if code will run under pycharm then
# the following must be executed prior:

# python3 -m venv venv
# source venv/bin/activate
# pip install flask flask_cors


def ensure_venv():
    """Create the app's virtual environment (venv/) on first run.

    Raspberry Pi OS refuses pip installs into the system Python (PEP 668), so the app keeps
    its own environment next to this file.
    """
    if not os.path.exists(PYTHON):
        print("[python] Creating virtual environment...")
        subprocess.check_call([sys.executable, "-m", "venv", VENV_PATH])
        print("[python] Virtual environment created.")

def ensure_package(package_name):
    """Install a package into the app's venv if it can't be imported.

    Args:
        package_name: Import name of the package (also used as the pip name).
    """
    try:
        __import__(package_name)
    except ImportError:
        print(f"Installing missing package: {package_name}...")
        subprocess.check_call([PIP, "install", package_name])
        print(f"Package '{package_name}' was installed successfully.")

def running_under_pycharm():
    """Check whether the app runs under PyCharm's debugger.

    Returns:
        True when pydevd is loaded; the venv set-up is skipped then, since PyCharm
        provides the interpreter.
    """
    return 'pydevd' in sys.modules

# The debugger tends to act weird in Raspbian when we run code under Pycharm
if not running_under_pycharm():
    ensure_venv()
    # Now import from the venv
    sys.path.insert(0, os.path.join(VENV_PATH, "lib", "python3.11", "site-packages"))
    for package in ['flask', 'flask_cors']:
        ensure_package(package)
else:
    print("[python] Skipping venv creation under PyCharm debugger")

from flask import Flask, jsonify, render_template, request, Response

SOCKET_PATH = "/run/frankenRadio/frankenRadio_daemon.sock"

# Live motion predictions (optional): the spiking network in ../snn classifies every 5-second
# window of the daemon's event stream. Needs numpy + onnxruntime and ../snn/models/motion_snn.onnx;
# without them the page says why, and the radio controls work as before.
SNN_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "snn"))
MOTION_MODEL = os.path.join(SNN_DIR, "models", "motion_snn.onnx")
EVENTS_SOCKET_PATH = os.path.join(os.path.dirname(SOCKET_PATH), "frankenRadio_events.sock")
MOTION_HISTORY = 12  # windows kept for the page's timeline (one minute)
MOVED_LOG = 200      # motion windows kept for the page's device-name box

motion_lock = threading.Lock()
motion = {"status": "starting", "detail": "", "latest": None, "history": [], "moved": []}


def devices_behind_motion(ids):
    """Get the names of the devices whose signal changed in a motion window.

    The event stream only carries hashed ids, so the daemon turns them back into names over
    the local command socket (cmd=resolve_devices). Names never enter the stream or recordings.

    Args:
        ids: Event-stream ids of the devices whose RSSI left their baseline.

    Returns:
        {"names": sorted named devices, "unnamed": how many had no name}, plus "error" if the
        daemon couldn't be asked.
    """
    if not ids:
        return {"names": [], "unnamed": 0}
    try:
        found = json.loads(call_daemon("cmd=resolve_devices", f" ids={','.join(ids)}", verbose=False))
    except Exception as e:
        return {"names": [], "unnamed": len(ids), "error": str(e)}
    names = sorted({d["name"] for d in found if d.get("name")})
    return {"names": names, "unnamed": len(ids) - sum(1 for d in found if d.get("name"))}


def set_motion(status, detail=""):
    """Set the motion panel's status and explanation, thread-safely.

    Args:
        status: "starting", "waiting", "running" or "unavailable".
        detail: Text shown on the page, e.g. what is missing.
    """
    with motion_lock:
        motion["status"], motion["detail"] = status, detail


def motion_monitor():
    """Background thread: run the SNN on the daemon's event stream and publish the results.

    Loads the ONNX model once, then classifies every 5-second window, keeping the latest
    prediction, a one-minute history and, for motion windows, the devices behind it. If the
    model or its packages are missing it reports why and stops; if the event stream is
    unavailable it retries every 5 seconds.
    """
    try:
        sys.path.insert(0, SNN_DIR)
        from events import LABELS
        from infer import load_onnx, socket_windows
        encoder, run = load_onnx(MOTION_MODEL)
        motion["window"] = encoder.window
    except Exception as e:  # missing packages or model: report it and leave the rest of the app alone
        set_motion("unavailable", f"model not loaded ({e}); see src/python/snn/README.md")
        return

    while True:
        try:
            encoder.reset()
            set_motion("waiting", "connected to the event stream; start discovery to see predictions")
            for events, t0, _ in socket_windows(EVENTS_SOCKET_PATH, encoder.window):
                spikes = run(encoder.encode(events, t0)[:, None, :])
                counts = [int(c) for c in spikes.sum(axis=0)[0]]
                window = {"time": t0, "label": LABELS[counts.index(max(counts))],
                          "spikes": counts, "events": len(events)}
                moved = None
                if window["label"] == "motion":
                    moved = dict(devices_behind_motion(sorted(encoder.last_deviations)), time=t0)
                with motion_lock:
                    motion["status"], motion["detail"], motion["latest"] = "running", "", window
                    motion["history"] = (motion["history"] + [window])[-MOTION_HISTORY:]
                    if moved:
                        motion["moved"] = (motion["moved"] + [moved])[-MOVED_LOG:]
            set_motion("unavailable", "the daemon closed the event stream")
        except OSError as e:
            set_motion("unavailable", f"no event stream at {EVENTS_SOCKET_PATH} ({e.strerror or e}); is the daemon running?")
        time.sleep(5)  # retry: the daemon may be starting or restarting


def call_daemon(payload: str, args: str, timeout=5, verbose=True):
    """Send one command to the daemon's command socket and return its JSON reply.

    Args:
        payload: The command, e.g. "cmd=list_devices".
        args: Extra arguments appended to the command, e.g. " path=/org/bluez/...".
        timeout: Seconds to wait for the daemon.
        verbose: Print each step to the console; background calls pass False.

    Returns:
        The daemon's reply, as JSON text.

    Raises:
        OSError: The socket is missing or the daemon didn't answer in time.
    """
    log = print if verbose else (lambda *a: None)  # background calls stay quiet
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)

    try:
        data = b""
        payload += args # In case we're passing arguments to daemon's command
        log("[python] connecting...")
        s.connect(SOCKET_PATH)
        log("[python] sending:", payload)
        s.sendall(payload.encode("utf-8"))
        s.shutdown(socket.SHUT_WR)
        log("[python] shutdown write side")

        while True:
            try:
                chunk = s.recv(4096)
            except socket.timeout:
                print("[python] recv TIMED OUT")
                raise
            if not chunk:
                break
            data += chunk
        result = data.decode("utf-8")
        log("[python] result in call_daemon:", result)

        return result
    finally:
        log("[python] closing socket")
        s.close()
app = Flask(__name__)

# UI route
@app.route("/")
def home():
    """Serve the FrankenRadio page.

    Returns:
        The rendered index.html.
    """
    return render_template("index.html")

# API route with POST (frankenRadio daemon interop)
@app.route("/api/daemon", methods=["POST"])
def daemon_command():
    """Forward a command from the page to the daemon.

    Expects JSON {"command": "cmd=...", "data": " key=value ..."}.

    Returns:
        The daemon's JSON reply, or {"error": ...} with status 500 if it can't be reached.
    """
    data = request.get_json(force=True)
    print("[flask] daemon_command - request json:", data)
    cmd = data.get("command", "")
    args = data.get("data", "")

    try:
        result = call_daemon(cmd, args)
        return Response(result, mimetype="application/json")
    except Exception as e:
        return Response('{"error": "%s"}' % str(e), mimetype="application/json", status=500)

# Latest motion prediction and the last minute of windows, polled by the page
@app.route("/api/motion")
def motion_status():
    """Report the latest motion prediction, polled by the page every 2 seconds.

    Returns:
        JSON with status, detail, latest window, one-minute history, the devices behind recent
        motion windows, the window length and the server time.
    """
    with motion_lock:
        return jsonify(dict(motion, now=time.time()))

if __name__ == "__main__":
    threading.Thread(target=motion_monitor, daemon=True).start()
    # Debug mode is off: with host 0.0.0.0, Flask's debugger would let anyone on the network run code on the Pi
    app.run(host="0.0.0.0", port=5000) # Access it from anywhere (localhost and wi-fi)
    # app.run(debug=True) # Debugging: bind to localhost only