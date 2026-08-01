#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <esp_camera.h>
#include <PubSubClient.h>
#include <vector>

#include "OV2640.h"
#include "OV2640Streamer.h"
#include "CRtspSession.h"

#include <ESP32_OV5640_AF.h>      // Autofokus für OV5640

#include "secrets.h"

// ---- Freenove ESP32-S3 WROOM CAM (N16R8) – OV2640/OV5640 Pinning ----
// Layout entspricht der Freenove-CAM (kompatibel mit ESP32-S3-EYE).
//
// pin_pwdn und pin_reset sind -1, weil das Board diese Leitungen nicht auf
// den ESP führt. Folge: Der Sensor lässt sich nur per Power-Cycle
// zurücksetzen — siehe cameraInit().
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

// Micro-RTSP schließt die Sockets zwar (s->stop()), gibt die von uns
// heap-allozierten WiFiClients aber nie frei — siehe platglue-esp32.h.
// Also merken wir sie uns und räumen selbst auf.
static std::vector<WiFiClient*> heapClients;

// ---- MQTT: nur Statusmeldungen, keine Befehle -------------------------
// Bewusst ohne Kommando-Topic und ohne HA-Discovery: Die Kamera lässt sich
// per Software nicht wieder einschalten (siehe cameraInit()). Ein Schalter
// in Home Assistant wäre eine Falle — ein Klick, und das Bild bleibt bis
// zum Kaltstart weg. Abgeschaltet wird über die Steckdose davor.
WiFiClient   mqttNet;
PubSubClient mqtt(mqttNet);

static const char* T_AVAIL = "katzentraenke/cam/available";
static const char* T_DIAG  = "katzentraenke/cam/diag";

static bool camOn = false;

// Optionale "Kamera schaut"-LED an einem GPIO. Die rote LED auf dem Board
// hängt an der Versorgung und ist per Software nicht abschaltbar.
// -1 = keine LED angeschlossen.
#define CAM_LED_PIN         -1
#define CAM_LED_ACTIVE_LOW   0

static void setCamLed(bool on) {
    if (CAM_LED_PIN < 0) return;
    digitalWrite(CAM_LED_PIN, CAM_LED_ACTIVE_LOW ? !on : on);
}

// Sensor-Grundeinstellungen + AF-Firmware.
static void initSensor() {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return;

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

// Läuft nur beim Boot. Im laufenden Betrieb lässt sich die Kamera NICHT
// abschalten und wieder einschalten: pin_pwdn und pin_reset sind auf diesem
// Board beide -1, der OV5640 hängt also ohne Reset-Leitung am ESP. Nach
// esp_camera_deinit() bringt ihn weder esp_camera_init() noch ESP.restart()
// zurück — bei einem Neustart wird der Sensor ja nicht stromlos. Port 554 ist
// danach zwar wieder offen, es kommen aber keine Frames mehr an; Frigate
// bleibt dauerhaft bei 0 fps. Nur ein echter Power-Cycle hilft.
static bool cameraInit() {
    if (camOn) return true;

    esp_err_t err = cam.init(cam_config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return false;
    }
    initSensor();

    rtspServer.begin();
    streamer = new OV2640Streamer(&cam);

    camOn = true;
    setCamLed(true);
    Serial.printf("Kamera AN — rtsp://%s:554/mjpeg/1\n",
                  WiFi.localIP().toString().c_str());
    return true;
}

// Micro-RTSP räumt beendete Sessions selbst ab, gibt unsere WiFiClients aber
// nicht frei. Sind keine Sessions mehr offen, kann kein Pointer mehr in
// Benutzung sein — dann ist das Löschen sicher.
static void reapClients() {
    if (heapClients.empty() || streamer->anySessions()) return;
    for (WiFiClient* c : heapClients) delete c;
    heapClients.clear();
}

// Uptime, freier Heap und RSSI. Bei Frame-Aussetzern ist meist das WLAN
// schuld — damit sieht man den Verlauf, statt zu raten.
static void publishDiag() {
    char payload[160];
    snprintf(payload, sizeof(payload),
             "{\"uptime_s\":%lu,\"heap\":%lu,\"psram\":%lu,\"rssi\":%d,\"cam\":\"%s\"}",
             (unsigned long)(millis() / 1000),
             (unsigned long)ESP.getFreeHeap(),
             (unsigned long)ESP.getFreePsram(),
             WiFi.RSSI(), camOn ? "on" : "off");
    mqtt.publish(T_DIAG, payload);
}

static void mqttLoop() {
    if (mqtt.connected()) {
        mqtt.loop();
        static uint32_t lastDiag = 0;
        uint32_t now = millis();
        if (now - lastDiag > 60000) { lastDiag = now; publishDiag(); }
        return;
    }

    static uint32_t lastTry = 0;
    uint32_t now = millis();
    if (lastTry && now - lastTry < 5000) return;   // alle 5 s ein Versuch
    lastTry = now;

    // LWT: fällt die Kamera aus, steht das Availability-Topic auf offline
    if (mqtt.connect(HOSTNAME, MQTT_USER, MQTT_PASS, T_AVAIL, 0, true, "offline")) {
        Serial.println("MQTT verbunden");
        mqtt.publish(T_AVAIL, "online", true);
        publishDiag();
    } else {
        Serial.printf("MQTT connect failed, rc=%d\n", mqtt.state());
    }
}

static void initWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(HOSTNAME);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("WiFi connecting");
    while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print('.'); }
    Serial.printf("\nIP: %s\n", WiFi.localIP().toString().c_str());
}

// Bricht das WLAN weg, hilft kein MQTT und kein RTSP mehr. Erst neu verbinden
// lassen, und wenn das nach 2 min nichts bringt, neu starten — die Kamera
// hängt im Bad, da will niemand den Stecker ziehen.
static void watchWifi() {
    static uint32_t downSince = 0;
    if (WiFi.status() == WL_CONNECTED) { downSince = 0; return; }

    uint32_t now = millis();
    if (!downSince) {
        downSince = now;
        Serial.println("WLAN weg — versuche neu zu verbinden");
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS);
    } else if (now - downSince > 120000) {
        Serial.println("WLAN seit 2 min weg — Neustart");
        ESP.restart();
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\nesp32cam-frigate boot");

    if (CAM_LED_PIN >= 0) pinMode(CAM_LED_PIN, OUTPUT);
    setCamLed(false);

    initWifi();

    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.begin();

    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setSocketTimeout(2);         // toter Broker darf den Stream nicht ausbremsen
    mqtt.setKeepAlive(30);

    if (!cameraInit()) {
        Serial.println("Camera init beim Boot fehlgeschlagen — reboot in 3s");
        delay(3000);
        ESP.restart();
    }
}

void loop() {
    ArduinoOTA.handle();
    watchWifi();
    mqttLoop();

    streamer->handleRequests(0);
    reapClients();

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
        heapClients.push_back(heapClient);
        streamer->addSession(heapClient);
    }
}
