import sys
import subprocess
import socket

class DependencyChecker:
    @staticmethod
    def ensure_package(package_name):
        try:
            __import__(package_name)
        except ImportError:
            print(f"Installing missing package: {package_name}...")
            subprocess.check_call([sys.executable, "-m", "pip", "install", package_name])
            print(f"Package '{package_name}' was installed successfully.")

packages = ['flask', 'flask_cors']

for package in packages:
    DependencyChecker.ensure_package(package)

from flask import Flask, render_template, request, Response

SOCKET_PATH = "/run/frankenRadio/frankenRadio_daemon.sock"

def call_daemon(payload: str, timeout=5):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)

    try:
        data = b""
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
    try:
        result = call_daemon(cmd)
        return Response(result, mimetype="application/json")
    except Exception as e:
        return Response('{"error": "%s"}' % str(e), mimetype="application/json", status=500)

if __name__ == "__main__":
    app.run(debug=True)

