# Smarte Katzentränke: ESP32-S3-Kamera + Frigate + Home Assistant

[English version](README.md)

Meine zwei Katzen trinken nur am Wasserhahn im Bad, und ich habe ständig
vergessen, ihn wieder zuzudrehen. Ein Bewegungsmelder konnte Katze und Mensch
nicht unterscheiden, der Hahn ging also auch bei mir auf. Jetzt erkennt eine
Kamera die Katzen, und der Hahn öffnet nur noch für sie.

Die Geschichte dazu:
https://bastelix-lab.com/blog/smarte-katzentraenke-frigate-esp32

## So funktioniert es

```
ESP32-S3 + OV5640 ──MJPEG/RTSP──► Frigate + Coral TPU ──MQTT──► Home Assistant ──Zigbee──► Ventil
```

- Frigate sieht eine Katze in der Zone `becken`, Home Assistant öffnet das Ventil.
- Zwei Minuten nach der letzten Erkennung schließt das Ventil wieder.
- Die Automatik läuft von 5 bis 23 Uhr.
- Badtür zu heißt Kamera aus: Ein Türkontakt schaltet die Steckdose vor dem
  Netzteil der Kamera.

## Dateien

| Datei | Inhalt |
|-------|--------|
| `src/main.cpp`, `platformio.ini` | Firmware der Kamera (PlatformIO): MJPEG über RTSP, Autofokus, OTA, Status über MQTT |
| `include/secrets.h.example` | Als `secrets.h` kopieren, WLAN und MQTT eintragen |
| `frigate-snippet.yaml` | go2rtc-Stream, Kamera und Zone für Frigate (läuft auf 0.18) |
| `ha-automation.yaml` | Die Automation für das Ventil |
| `ha-kamera-privacy.yaml` | Kamera aus, wenn die Badtür zu ist |

## Hardware

- Freenove ESP32-S3 WROOM CAM (8 MB Flash, 8 MB PSRAM) mit OV5640-Sensor
- Zigbee-Wasserventil Sonoff SWV, es geht jedes Ventil, das Home Assistant schalten kann
- Coral USB Accelerator für Frigate
- Türkontakt und eine schaltbare Steckdose für das Netzteil der Kamera

## Einrichten

1. `cp include/secrets.h.example include/secrets.h` und die eigenen Werte eintragen.
2. Das erste Mal per USB flashen: `pio run -e freenove_esp32s3 -t upload`.
   Später über WLAN: `pio run -e freenove_esp32s3_ota -t upload`.
3. Bild testen: `ffplay -rtsp_transport tcp rtsp://ESP-IP:554/mjpeg/1`.
4. `frigate-snippet.yaml` in die Frigate-Konfiguration übernehmen und die Zone
   `becken` auf dem eigenen Waschbecken einzeichnen.
5. Beide `ha-*.yaml` in Home Assistant übernehmen und die Entity-Namen anpassen.

## Gut zu wissen

- **Die Sache mit `dog`:** Frigate hält meine Maine Coon oft für einen Hund,
  deshalb zählt `dog` mit. Wer wirklich einen Hund hat, nimmt das raus.
- **Keine eigene Zeitgrenze:** Solange Frigate eine Katze meldet, läuft das
  Wasser. Wer eine Maximallaufzeit braucht, muss sie ergänzen.
- **Kamera aus heißt Strom aus:** Auf diesem Board sind die Reset-Leitungen des
  Sensors nicht angeschlossen. Per Software abgeschaltet kommt die Kamera erst
  wieder, wenn sie kurz stromlos war, deshalb die Steckdose. Nach dem Einschalten
  dauert es einige Minuten, bis Frigate wieder ein Bild hat.
- **Nur eine Verbindung:** Der ESP bedient einen einzigen RTSP-Client. Frigate
  geht über go2rtc, `ffplay` nach dem Testen also wieder schließen.
- **Kein Infrarot:** Nachts braucht die Kamera etwas Licht.

## Lizenz und Anpassungen

Private, nicht-kommerzielle Nutzung ist erlaubt (PolyForm Noncommercial 1.0.0,
siehe [LICENSE.md](LICENSE.md)). Kommerzielle Nutzung nur nach Absprache. Ohne
Gewähr, Nachbau auf eigenes Risiko. Fassungen, die vor dem 16.12.2026
veröffentlicht wurden, standen unter der MIT-Lizenz.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

Fertige Geräte oder Bausätze verkaufe ich nicht. Wenn du eine Anpassung für
deinen eigenen Aufbau brauchst, findest du mich auf Fiverr:
https://de.fiverr.com/bastelixiot
