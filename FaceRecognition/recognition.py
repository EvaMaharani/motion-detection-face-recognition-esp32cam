
import cv2
import numpy as np
import os

# Lokasi model dan label
trainer_path = "trainer"

model_path = os.path.join(trainer_path, "trainer.yml")
label_path = os.path.join(trainer_path, "labels.npy")

# Periksa apakah model sudah tersedia
if not os.path.exists(model_path) or not os.path.exists(label_path):
    print("Model belum tersedia. Silakan lakukan training terlebih dahulu.")
    exit()

# Memuat model
recognizer = cv2.face.LBPHFaceRecognizer_create()
recognizer.read(model_path)

# Memuat identitas
labels = np.load(label_path, allow_pickle=True).item()

# Memilih foto untuk pengujian
image_path = input("Masukkan lokasi foto: ")

if not os.path.exists(image_path):
    print("Foto tidak ditemukan.")
    exit()

image = cv2.imread(image_path)

if image is None:
    print("Foto tidak dapat dibaca.")
    exit()

gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)

# Mendeteksi wajah
detector = cv2.CascadeClassifier(
    cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
)

faces = detector.detectMultiScale(
    gray,
    scaleFactor=1.2,
    minNeighbors=5
)

if len(faces) == 0:
    print("Wajah tidak ditemukan.")
else:
    for (x, y, w, h) in faces:
        face = gray[y:y+h, x:x+w]
        face = cv2.resize(face, (200, 200))

        label, confidence = recognizer.predict(face)

        if confidence < 70 and label in labels:
            name = labels[label]
            print("Wajah dikenali:", name)
        else:
            print("Wajah tidak dikenal.")

        cv2.rectangle(
            image,
            (x, y),
            (x+w, y+h),
            (0, 255, 0),
            2
        )

        cv2.putText(
            image,
            name if confidence < 70 and label in labels else "Unknown",
            (x, y-10),
            cv2.FONT_HERSHEY_SIMPLEX,
            0.8,
            (0, 255, 0),
            2
        )

# Menampilkan hasil
cv2.imshow("Face Recognition", image)
cv2.waitKey(0)
cv2.destroyAllWindows()
