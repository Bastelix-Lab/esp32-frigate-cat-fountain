# esp32cam-frigate — Smart-Katzentränke

ESP32-S3 Kamera überwacht das Waschbecken im Bad. Wenn die Katze drin steht,
öffnet Home Assistant das **Zigbee-Magnetventil** am Wasserhahn. Geht sie weg,
läuft das Wasser noch kurz nach und schließt dann automatisch.

**Problem das das löst:** Wasserhahn wird sonst von Hand offen gelassen und
manchmal vergessen → viel Wasserverlust.

## Pipeline
```
ESP32-S3 + OV5640 ──MJPEG/RTSP──► Frigate (NUC) ──► Coral TPU ──► MQTT
                                                                    │
                                                          Home Assistant
                                                                    │
                                                       Zigbee-Magnetventil
                                                       am Waschbecken
```

## Hardware
- Board: Freenove ESP32-S3 WROOM CAM (N16R8 — 16 MB Flash, 8 MB OPI-PSRAM)
- Sensor: OV5640 (Pin-Mapping wie ESP32-S3-EYE, in `src/main.cpp`)
- Stream: 1280x720, MJPEG, ~10 fps (Frigate detect läuft auf 5 fps)
- Ventil: bereits vorhanden, Zigbee, als `switch.magnetventil_waschbecken` in HA

## Kamerapositionierung
- Möglichst von oben/schräg aufs Becken — Katze muss als ganzes Tier sichtbar sein,
  sonst hat Coral Mühe sie als `cat` zu klassifizieren (nur Kopf reicht oft nicht).
- USB-Versorgung (5V) am besten dauerhaft, kein Akkubetrieb.

## Build & Flash
1. `cp include/secrets.h.example include/secrets.h` und WLAN eintragen
2. `pio run -t upload` (erstes Mal per USB-C)
3. Spätere Updates: OTA, Hostname `esp32cam-katze`
4. Test: `ffplay -rtsp_transport tcp rtsp://<ip>:554/mjpeg/1`

## Frigate
- `frigate-snippet.yaml` in die Frigate `config.yaml` einfügen
- Zone `becken` in der Frigate-UI exakt aufs Waschbecken zeichnen,
  damit die Katze auf dem Klobrillen-Rand daneben nicht triggert
- Container neu starten

## Home Assistant
- `ha-automation.yaml` enthält Helper (input_boolean, input_number) und 3 Automationen:
  - **Wasser an** wenn eine Katze in der Zone gesichtet wird, aktiv von 6 bis 23 Uhr.
    2 Minuten nach der letzten Erkennung geht das Wasser wieder aus.
  - **Sicherheits-Cutoff** nach max. 3 min (gegen den Fall dass Frigate eine
    Wäscheflocke dauerhaft für eine Katze hält)
  - **Sofort aus** wenn der Master-Schalter ausgeht

Dazu ein `input_boolean.katzentraenke_aktiv` als Master-Schalter — falls du
mal selber im Bad bist und die Automatik nervt.

## Bekannte Limits
- ESP32-S3 hat **kein H.264 in Hardware** → MJPEG, höhere CPU-Last bei Frigate
  (für eine Kamera unproblematisch).
- Micro-RTSP: eine Client-Session gleichzeitig (Frigate reicht).
- Bei schlechtem WLAN → Frame-Drops; ggf. externe Antenne am U.FL der Freenove-Cam.

## TODO
- [ ] Pin-Mapping gegen finales Freenove-Datenblatt verifizieren
- [ ] Kamera am Bad-Standort montieren, Zone in Frigate einzeichnen
- [ ] Helper + Automationen in HA importieren
- [ ] Erste Nacht beobachten (False-Positives bei Nacht? IR ist nicht dran)
- [ ] Optional: Nacht-Beleuchtung dezent zuschalten, damit Coral was sieht

## Lizenz und Anpassungen

Private, nicht-kommerzielle Nutzung ist erlaubt (PolyForm Noncommercial 1.0.0,
siehe [LICENSE.md](LICENSE.md)). Kommerzielle Nutzung nur nach Absprache. Ohne
Gewähr, Nachbau auf eigenes Risiko. Fassungen, die vor dem 16.12.2026
veröffentlicht wurden, standen unter der MIT-Lizenz.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

Fertige Geräte oder Bausätze verkaufe ich nicht. Wenn du eine Anpassung für
deinen eigenen Aufbau brauchst, findest du mich auf Fiverr:
https://de.fiverr.com/bastelixiot
