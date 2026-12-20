
import cv2
import numpy as np
import os
from pathlib import Path
from flask import Flask, request, jsonify

app = Flask(__name__)

BASE_DIR = Path(__file__).resolve().parent
TRAINER_DIR = BASE_DIR / "trainer"
UPLOAD_DIR = BASE_DIR / "received_images"

UPLOAD_DIR.mkdir(exist_ok=True)

MODEL_PATH = TRAINER_DIR / "trainer.yml"
LABEL_PATH = TRAINER_DIR / "labels.npy"

if not MODEL_PATH.exists() or not LABEL_PATH.exists():
    raise FileNotFoundError(
        "Model belum tersedia. Jalankan training.py terlebih dahulu."
    )

# Memuat model LBPH dan identitas
recognizer = cv2.face.LBPHFaceRecognizer_create()
recognizer.read(str(MODEL_PATH))

labels = np.load(str(LABEL_PATH), allow_pickle=True).item()

# Menyiapkan deteksi wajah
detector = cv2.CascadeClassifier(
    cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
)

CONFIDENCE_LIMIT = 70



@app.route("/upload", methods=["POST"])
def upload_photo():

    if "image" not in request.files:
        return jsonify({
            "status": "error",
            "message": "Foto tidak ditemukan"
        }), 400

    image_file = request.files["image"]
    image_bytes = image_file.read()

    image_array = np.frombuffer(image_bytes, np.uint8)
    image = cv2.imdecode(image_array, cv2.IMREAD_COLOR)

    if image is None:
        return jsonify({
            "status": "error",
            "message": "Foto tidak dapat dibaca"
        }), 400

    # Menyimpan foto yang diterima
    filepath = UPLOAD_DIR / "foto_terbaru.jpg"
    cv2.imwrite(str(filepath), image)

    print("\nFoto berhasil diterima.")

    # Mengubah foto menjadi grayscale
    gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
    gray = cv2.equalizeHist(gray)

    # Mencoba mendeteksi wajah dari beberapa posisi foto
    rotations = [
        gray,
        cv2.rotate(gray, cv2.ROTATE_90_CLOCKWISE),
        cv2.rotate(gray, cv2.ROTATE_90_COUNTERCLOCKWISE),
        cv2.rotate(gray, cv2.ROTATE_180)
    ]

    faces = ()

    for rotated_image in rotations:
        detected_faces = detector.detectMultiScale(
            rotated_image,
            scaleFactor=1.1,
            minNeighbors=4,
            minSize=(60, 60)
        )

        if len(detected_faces) > 0:
            gray = rotated_image
            faces = detected_faces
            break

    print("Ukuran foto:", image.shape)
    print("Jumlah wajah terdeteksi:", len(faces))

    results = []

    if len(faces) == 0:
        print("Wajah tidak ditemukan.")

        return jsonify({
            "status": "success",
            "message": "Wajah tidak ditemukan",
            "faces": []
        })

    # Mengenali setiap wajah
    for (x, y, w, h) in faces:

        face = gray[y:y+h, x:x+w]
        face = cv2.resize(face, (200, 200))

        label, confidence = recognizer.predict(face)

        if confidence < CONFIDENCE_LIMIT and label in labels:
            name = str(labels[label])
            status = "Dikenali"
        else:
            name = "Tidak dikenal"
            status = "Tidak dikenal"

        results.append({
            "name": name,
            "status": status,
            "confidence": round(float(confidence), 2)
        })

        print("Hasil:", name, "| Confidence:", round(float(confidence), 2))

    return jsonify({
        "status": "success",
        "message": "Pengenalan wajah selesai",
        "faces": results
    })



if __name__ == "__main__":
    app.run(
        host="0.0.0.0",
        port=5000,
        debug=False
    )
