import sys
import subprocess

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

from flask import Flask, render_template, jsonify, request

app = Flask(__name__)

# UI route
@app.route("/")
def home():
    return render_template("index.html")

# API route
@app.route("/api/data", methods=["GET"])
def get_data():
    sample_data = {"message": "Hello from Flask API!"}
    return jsonify(sample_data)

# API route with POST
@app.route("/api/submit", methods=["POST"])
def submit_data():
    data = request.json
    return jsonify({"received": data})

if __name__ == "__main__":
    app.run(debug=True)

