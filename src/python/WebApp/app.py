import sys
import subprocess
import socket
import os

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
    if not os.path.exists(PYTHON):
        print("[python] Creating virtual environment...")
        subprocess.check_call([sys.executable, "-m", "venv", VENV_PATH])
        print("[python] Virtual environment created.")

def ensure_package(package_name):
    try:
        __import__(package_name)
    except ImportError:
        print(f"Installing missing package: {package_name}...")
        subprocess.check_call([PIP, "install", package_name])
        print(f"Package '{package_name}' was installed successfully.")

def running_under_pycharm():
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

from flask import Flask, render_template, request, Response

SOCKET_PATH = "/run/frankenRadio/frankenRadio_daemon.sock"

def call_daemon(payload: str, args: str, timeout=5):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)

    try:
        data = b""
        payload += args # In case we're passing arguments to daemon's command
        print("[python] connecting...")
        s.connect(SOCKET_PATH)
        print("[python] sending:", payload)
        s.sendall(payload.encode("utf-8"))
        s.shutdown(socket.SHUT_WR)
        print("[python] shutdown write side")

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
        print("[python] result in call_daemon:", result)

        return result
    finally:
        print("[python] closing socket")
        s.close()
app = Flask(__name__)

# UI route
@app.route("/")
def home():
    return render_template("index.html")

# API route with POST (frankenRadio daemon interop)
@app.route("/api/daemon", methods=["POST"])
def daemon_command():
    data = request.get_json(force=True)
    print("[flask] daemon_command - request json:", data)
    cmd = data.get("command", "")
    args = data.get("data", "")

    try:
        result = call_daemon(cmd, args)
        return Response(result, mimetype="application/json")
    except Exception as e:
        return Response('{"error": "%s"}' % str(e), mimetype="application/json", status=500)

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000, debug=True) # Access it from anywhere (localhost and wi-fi)
    # app.run(debug=True) # Bind to localhost