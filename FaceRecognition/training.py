
import cv2
import os
import numpy as np

dataset_path = "dataset"
trainer_path = "trainer"

recognizer = cv2.face.LBPHFaceRecognizer_create()
detector = cv2.CascadeClassifier(
    cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
)

faces = []
labels = []

label_id = 0
label_names = {}

for person_name in os.listdir(dataset_path):
    person_folder = os.path.join(dataset_path, person_name)

    if not os.path.isdir(person_folder):
        continue

    label_names[label_id] = person_name

    for image_name in os.listdir(person_folder):
        image_path = os.path.join(person_folder, image_name)

        image = cv2.imread(image_path)

        if image is None:
            continue

        gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
        detected_faces = detector.detectMultiScale(
            gray,
            scaleFactor=1.2,
            minNeighbors=5
        )

        for (x, y, w, h) in detected_faces:
            face = gray[y:y+h, x:x+w]
            face = cv2.resize(face, (200, 200))

            faces.append(face)
            labels.append(label_id)

    label_id += 1

if len(faces) == 0:
    print("Belum ada wajah untuk dilatih.")
else:
    recognizer.train(faces, np.array(labels))

    recognizer.save(os.path.join(trainer_path, "trainer.yml"))

    np.save(
        os.path.join(trainer_path, "labels.npy"),
        label_names
    )

    print("Training berhasil!")
    print("Jumlah wajah:", len(faces))
    print("Identitas:", label_names)
