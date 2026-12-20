/*
  ESP32-CAM PIR Motion Detector -> Kirim Foto ke Telegram
  Board  : AI Thinker ESP32-CAM (atau "ESP32 Wrover Module" + Huge APP)
  Library: UniversalTelegramBot, ArduinoJson (v6 atau v7)

  Perintah bot:
    /start  : daftar perintah
    /photo  : ambil & kirim foto
    /flash  : nyala/mati LED flash
    /piron  : aktifkan sensor PIR
    /piroff : matikan sensor PIR
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "esp_camera.h"
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

// ===================== KONFIGURASI =====================
const char* ssid     = "epaa";
const char* password = "maharani";
String chatId   = "5770843218";
String BOTtoken = "9151275137:AAG8dvKnp7elkC6ZgCEOM6Ei2iXgz8h05ng";   // jangan dibagikan / di-upload ke GitHub

// Pin PIR. Video memakai GPIO 2, tetapi GPIO 2 adalah pin strapping/SD card
// sehingga bisa mengganggu proses upload. GPIO 13 lebih aman.
// Jika tetap ingin GPIO 2, ubah menjadi 2.
#define PIR_PIN        13
#define FLASH_LED_PIN   4

const unsigned long botRequestDelay = 1000;    // interval cek pesan Telegram (ms)
const unsigned long motionCooldown  = 10000;   // jeda minimal antar notifikasi gerakan (ms)
// =======================================================

// Model kamera: AI THINKER
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27

#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

WiFiClientSecure clientTCP;
UniversalTelegramBot bot(BOTtoken, clientTCP);

bool flashState = LOW;
bool pirEnabled = false;
bool sendPhoto  = false;

unsigned long lastTimeBotRan  = 0;
unsigned long lastMotionTime  = 0;

void handleNewMessages(int numNewMessages);
String sendPhotoTelegram();
String sendPhotoToFlask(camera_fb_t *fb);

void connectWiFi() {
  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
    if (millis() - start > 20000) {       // timeout 20 detik, coba lagi
      WiFi.disconnect();
      WiFi.begin(ssid, password);
      start = millis();
    }
  }
  Serial.println();
  Serial.print("ESP32-CAM IP Address: ");
  Serial.println(WiFi.localIP());
}

void initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0       = Y2_GPIO_NUM;
  config.pin_d1       = Y3_GPIO_NUM;
  config.pin_d2       = Y4_GPIO_NUM;
  config.pin_d3       = Y5_GPIO_NUM;
  config.pin_d4       = Y6_GPIO_NUM;
  config.pin_d5       = Y7_GPIO_NUM;
  config.pin_d6       = Y8_GPIO_NUM;
  config.pin_d7       = Y9_GPIO_NUM;
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.fb_location  = CAMERA_FB_IN_PSRAM;
  config.grab_mode    = CAMERA_GRAB_LATEST;

  // Inisialisasi dengan spesifikasi tinggi agar buffer dialokasikan lebih besar
  if (psramFound()) {
    config.frame_size   = FRAMESIZE_UXGA;
    config.jpeg_quality = 10;   // 0-63, angka lebih kecil = kualitas lebih tinggi
    config.fb_count     = 2;
  } else {
    config.frame_size   = FRAMESIZE_SVGA;
    config.jpeg_quality = 12;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x\n", err);
    delay(1000);
    ESP.restart();
  }

  // Turunkan frame size agar frame rate awal lebih tinggi
  sensor_t* s = esp_camera_sensor_get();
  s->set_framesize(s, FRAMESIZE_SVGA);  // UXGA|SXGA|XGA|SVGA|VGA|CIF|QVGA|HQVGA|QQVGA
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);   // matikan brownout detector
  Serial.begin(115200);

  pinMode(FLASH_LED_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT);
  digitalWrite(FLASH_LED_PIN, flashState);

  connectWiFi();

  // Tanpa verifikasi sertifikat (praktis untuk proyek belajar).
  // Untuk keamanan lebih baik, gunakan:
  //   clientTCP.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  clientTCP.setInsecure();

  initCamera();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  // Permintaan foto dari perintah /photo
  if (sendPhoto) {
    Serial.println("Preparing photo");
    sendPhoto = false;
    sendPhotoTelegram();
  }

  // Deteksi gerakan
  if (pirEnabled && digitalRead(PIR_PIN) == HIGH &&
      (millis() - lastMotionTime > motionCooldown || lastMotionTime == 0)) {
    lastMotionTime = millis();
    Serial.print("Motion Detected, Value = ");
    Serial.println(digitalRead(PIR_PIN));

    String motion = "Terdeteksi gerakan!!\n";
    motion += "Foto akan segera dikirim\n";
    bot.sendMessage(chatId, motion, "");
    sendPhotoTelegram();
  }

  // Cek pesan baru dari Telegram
  if (millis() > lastTimeBotRan + botRequestDelay) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    while (numNewMessages) {
      Serial.println("got response");
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    lastTimeBotRan = millis();
  }
}



String sendPhotoToFlask(camera_fb_t *fb) {
  WiFiClient client;

  const char* host = "10.170.249.36";
  const int port = 5000;

  String boundary = "----ESP32CAMBoundary";

  String head = "--" + boundary + "\r\n";
  head += "Content-Disposition: form-data; name=\"image\"; filename=\"esp32-cam.jpg\"\r\n";
  head += "Content-Type: image/jpeg\r\n\r\n";

  String tail = "\r\n--" + boundary + "--\r\n";

  size_t totalLength = head.length() + fb->len + tail.length();

  Serial.println("Mengirim foto ke Flask...");

  if (!client.connect(host, port)) {
    Serial.println("Gagal terhubung ke Flask!");
    return "Status: Gagal terhubung ke server pengenalan wajah.";
  }

  client.println("POST /upload HTTP/1.1");
  client.println("Host: 10.170.249.36");
  client.println("Content-Type: multipart/form-data; boundary=" + boundary);
  client.println("Content-Length: " + String(totalLength));
  client.println("Connection: close");
  client.println();

  client.print(head);

  size_t sent = 0;

  while (sent < fb->len) {
    size_t chunkSize = min((size_t)1024, fb->len - sent);
    size_t written = client.write(fb->buf + sent, chunkSize);

    if (written == 0) {
      Serial.println("Pengiriman foto ke Flask terputus!");
      client.stop();
      return "Status: Pengiriman ke server gagal.";
    }

    sent += written;
  }

  client.print(tail);

  Serial.println("Menunggu hasil pengenalan wajah...");

  String response = "";
  unsigned long timeout = millis();

  while ((client.connected() || client.available()) &&
         millis() - timeout < 10000) {
    while (client.available()) {
      response += (char)client.read();
      timeout = millis();
    }
    delay(10);
  }

  client.stop();

  int bodyStart = response.indexOf("\r\n\r\n");

  if (bodyStart < 0) {
    return "Status: Respons server tidak valid.";
  }

  String responseBody = response.substring(bodyStart + 4);

  StaticJsonDocument<2048> doc;
  DeserializationError error = deserializeJson(doc, responseBody);

  if (error) {
    Serial.println("Gagal membaca JSON Flask.");
    Serial.println(responseBody);
    return "Status: Hasil pengenalan tidak dapat dibaca.";
  }

  String caption = "HASIL PENGENALAN WAJAH\n\n";

  JsonArray faces = doc["faces"].as<JsonArray>();

  if (faces.isNull() || faces.size() == 0) {
    caption += "Nama: Tidak diketahui\n";
    caption += "Status: Wajah tidak ditemukan.";
  } else {
    for (JsonObject face : faces) {
      const char* name = face["name"] | "Tidak diketahui";
      const char* status = face["status"] | "Tidak diketahui";
      float confidence = face["confidence"] | -1.0;

      caption += "Nama: " + String(name) + "\n";
      caption += "Status: " + String(status) + "\n";

      if (confidence >= 0) {
        caption += "Confidence: " + String(confidence, 2) + "\n";
      }

      caption += "\n";
    }
  }

  Serial.println("Hasil pengenalan:");
  Serial.println(caption);

  return caption;
}


String sendPhotoTelegram() {
  const char* myDomain = "api.telegram.org";
  String getAll  = "";
  String getBody = "";

  // Buang frame lama di buffer agar foto yang terkirim adalah yang terbaru
  camera_fb_t* old = esp_camera_fb_get();
  if (old) esp_camera_fb_return(old);

  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Camera capture failed");
    delay(1000);
    ESP.restart();
    return "Camera capture failed";
  }

  String caption = sendPhotoToFlask(fb);

  Serial.println("Connect to " + String(myDomain));

  if (clientTCP.connect(myDomain, 443)) {
    Serial.println("Connection successful");

    String head = "--RandomNerdTutorials\r\n";
    head += "Content-Disposition: form-data; name=\"chat_id\"\r\n\r\n";
    head += chatId + "\r\n";

    head += "--RandomNerdTutorials\r\n";
    head += "Content-Disposition: form-data; name=\"caption\"\r\n\r\n";
    head += caption + "\r\n";

    head += "--RandomNerdTutorials\r\n";
    head += "Content-Disposition: form-data; name=\"photo\"; filename=\"esp32-cam.jpg\"\r\n";
    head += "Content-Type: image/jpeg\r\n\r\n";

    String tail = "\r\n--RandomNerdTutorials--\r\n";

    uint32_t imageLen = fb->len;
    uint32_t extraLen = head.length() + tail.length();
    uint32_t totalLen = imageLen + extraLen;

    clientTCP.println("POST /bot" + BOTtoken + "/sendPhoto HTTP/1.1");
    clientTCP.println("Host: " + String(myDomain));
    clientTCP.println("Content-Length: " + String(totalLen));
    clientTCP.println("Content-Type: multipart/form-data; boundary=RandomNerdTutorials");
    clientTCP.println();
    clientTCP.print(head);

    uint8_t* fbBuf = fb->buf;
    size_t fbLen = fb->len;
    for (size_t n = 0; n < fbLen; n += 1024) {
      size_t chunkSize = min((size_t)1024, fbLen - n);
      clientTCP.write(fbBuf + n, chunkSize);
    }

    clientTCP.print(tail);

    esp_camera_fb_return(fb);

    int waitTime = 10000;   // timeout 10 detik
    long startTimer = millis();
    boolean state = false;

    while ((startTimer + waitTime) > millis()) {
      Serial.print(".");
      delay(100);
      while (clientTCP.available()) {
        char c = clientTCP.read();
        if (c == '\n') {
          if (getAll.length() == 0) state = true;
          getAll = "";
        } else if (c != '\r') {
          getAll += String(c);
        }
        if (state == true) {
          getBody += String(c);
        }
        startTimer = millis();
      }
      if (getBody.length() > 0) break;
    }
    clientTCP.stop();
    Serial.println();
    Serial.println(getBody);
  } else {
    esp_camera_fb_return(fb);   // lepaskan buffer agar tidak bocor memori
    getBody = "Connected to api.telegram.org failed.";
    Serial.println("Connected to api.telegram.org failed.");
  }
  return getBody;
}

void handleNewMessages(int numNewMessages) {
  Serial.print("Handle New Messages: ");
  Serial.println(numNewMessages);

  for (int i = 0; i < numNewMessages; i++) {
    // Chat ID pengirim
    String chat_id = String(bot.messages[i].chat_id);
    if (chat_id != chatId) {
      bot.sendMessage(chat_id, "Unauthorized user", "");
      continue;
    }

    // Cetak pesan yang diterima
    String text = bot.messages[i].text;
    Serial.println(text);

    if (text == "/flash") {
      flashState = !flashState;
      digitalWrite(FLASH_LED_PIN, flashState);
      bot.sendMessage(chatId, flashState ? "Flash LED menyala" : "Flash LED mati", "");
    }

    if (text == "/photo") {
      sendPhoto = true;
      Serial.println("New photo request");
    }

    if (text == "/piron") {
      pirEnabled = true;
      bot.sendMessage(chatId, "PIR sensor sudah aktif. Saat terjadi gerakan, Anda akan mendapat notifikasi dan foto.", "");
    }

    if (text == "/piroff") {
      pirEnabled = false;
      bot.sendMessage(chatId, "PIR sensor sudah mati. Anda tidak akan mendapat notifikasi gerakan.", "");
    }

    if (text == "/start") {
      String welcome = "Selamat datang di ESP32-CAM Telegram Bot.\n";
      welcome += "Berikut adalah hal yang dapat Anda lakukan:\n";
      welcome += "/photo : Ambil foto\n";
      welcome += "/flash : Menyalakan/mematikan flash LED\n";
      welcome += "/piron : Mengaktifkan sensor PIR\n";
      welcome += "/piroff : Mematikan sensor PIR\n\n";
      welcome += "Anda juga akan mendapatkan notifikasi saat terjadi gerakan.\n";
      bot.sendMessage(chatId, welcome, "");
    }
  }
}
