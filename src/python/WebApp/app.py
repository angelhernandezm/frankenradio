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

