#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <esp_camera.h>

#include "OV2640.h"
#include "OV2640Streamer.h"
#include "CRtspSession.h"

#include <ESP32_OV5640_AF.h>      // Autofokus für OV5640

#include "secrets.h"

// ---- Freenove ESP32-S3 WROOM CAM (N16R8) – OV2640/OV5640 Pinning ----
// Layout entspricht der Freenove-CAM (kompatibel mit ESP32-S3-EYE).
static camera_config_t cam_config = {
    .pin_pwdn       = -1,
    .pin_reset      = -1,
    .pin_xclk       = 15,
    .pin_sscb_sda   = 4,
    .pin_sscb_scl   = 5,
    .pin_d7         = 16,
    .pin_d6         = 17,
    .pin_d5         = 18,
    .pin_d4         = 12,
    .pin_d3         = 10,
    .pin_d2         = 8,
    .pin_d1         = 9,
    .pin_d0         = 11,
    .pin_vsync      = 6,
    .pin_href       = 7,
    .pin_pclk       = 13,
    .xclk_freq_hz   = 20000000,
    .ledc_timer     = LEDC_TIMER_0,
    .ledc_channel   = LEDC_CHANNEL_0,
    .pixel_format   = PIXFORMAT_JPEG,
    .frame_size     = FRAMESIZE_SVGA,  // 800x600 — Coral COCO macht 320x320 intern, mehr braucht's nicht
    .jpeg_quality   = 12,
    .fb_count       = 2,
    .fb_location    = CAMERA_FB_IN_PSRAM,
    .grab_mode      = CAMERA_GRAB_LATEST,
};

OV2640      cam;
WiFiServer  rtspServer(554);
CStreamer*  streamer = nullptr;

static void initWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(HOSTNAME);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("WiFi connecting");
    while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print('.'); }
    Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\nesp32cam-frigate boot");

    esp_err_t err = cam.init(cam_config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x — reboot in 3s\n", err);
        delay(3000);
        ESP.restart();
    }
    Serial.println("Camera OK");

    sensor_t* s = esp_camera_sensor_get();
    if (s) {
        s->set_vflip(s, 0);
        s->set_hmirror(s, 0);
        // Alle Sensor-Settings auf Treiber-Defaults — Auto-AE/AWB regelt selbst.

        // ---- OV5640 Autofokus initialisieren ----
        // Sensor-ID 0x5640 = OV5640. Bei OV2640 (0x26..) wird's übersprungen.
        Serial.printf("Sensor PID: 0x%04x\n", s->id.PID);
        if (s->id.PID == 0x5640) {
            OV5640 ov5640;
            ov5640.start(s);                       // lädt AF-Firmware in den Sensor
            if (ov5640.focusInit() == 0) {
                Serial.println("OV5640 AF firmware OK");
                if (ov5640.autoFocusMode() == 0) {
                    Serial.println("OV5640 continuous AF aktiv");
                } else {
                    Serial.println("OV5640 AF-Mode konnte nicht aktiviert werden");
                }
            } else {
                Serial.println("OV5640 AF firmware Upload fehlgeschlagen");
            }
        }
    }

    initWifi();

    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.begin();

    rtspServer.begin();
    streamer = new OV2640Streamer(&cam);
    Serial.printf("RTSP @ rtsp://%s:554/mjpeg/1\n", WiFi.localIP().toString().c_str());
}

void loop() {
    ArduinoOTA.handle();

    streamer->handleRequests(0);

    static uint32_t lastFrameMs = 0;
    const  uint32_t msecPerFrame = 100;   // ~10 fps
    uint32_t now = millis();
    if (streamer->anySessions()) {
        if (now > lastFrameMs + msecPerFrame || now < lastFrameMs) {
            streamer->streamImage(now);
            lastFrameMs = now;
        }
    }

    WiFiClient newClient = rtspServer.accept();
    if (newClient) {
        // SOCKET ist WiFiClient* — Heap-Kopie, sonst stack-local nach Loop weg
        WiFiClient* heapClient = new WiFiClient(newClient);
        Serial.printf("RTSP client %s\n", heapClient->remoteIP().toString().c_str());
        streamer->addSession(heapClient);
    }
}
