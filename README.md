# Smart Cat Fountain — ESP32-S3 cam + Frigate + Home Assistant

My two cats only drink from the bathroom faucet, and I kept forgetting to
close it. A PIR sensor couldn't tell a cat from a human, so the tap also
opened for me. This repo is the fix: a camera that recognizes the cats and
opens the faucet only for them.

Full write-up (the PIR fail, the build, the "my Maine Coon is a dog" bug):
https://bastelix-lab.com/en/blog/smarte-katzentraenke-frigate-esp32

## Pipeline

```
ESP32-S3 + OV5640 ──MJPEG/RTSP──► Frigate (NUC) ──► Coral TPU ──► MQTT
                                                                    │
                                                          Home Assistant
                                                                    │
                                                       Zigbee valve on the
                                                       water line
```

## What's in here

| File | What it is |
|------|-----------|
| `src/main.cpp` | PlatformIO firmware: MJPEG over RTSP (port 554), OTA, OV5640 autofocus |
| `platformio.ini` | Build config for the Freenove ESP32-S3 WROOM CAM |
| `frigate-snippet.yaml` | Camera + zone + object config to merge into your Frigate `config.yaml` (tested on Frigate 0.17) |
| `ha-automation.yaml` | Home Assistant helpers + automations: open on cat, run-on delay, safety cutoff, master switch |
| `include/secrets.h.example` | Copy to `secrets.h`, put your WiFi in |

Code comments are partly German — the configs work regardless.

## Hardware

- Board: Freenove ESP32-S3 WROOM CAM (8 MB flash, 8 MB OPI PSRAM), pin
  mapping is ESP32-S3-EYE compatible (see `src/main.cpp`)
- Sensor: OV5640
- Stream: MJPEG over RTSP, ~10 fps. The S3 has **no hardware H.264** — for a
  single camera Frigate handles MJPEG fine, detect runs at 5 fps.
- Valve: any smart valve/switch Home Assistant can control. Mine is Zigbee,
  showing up as `switch.magnetventil_waschbecken` — replace with your entity.

## Build & flash

1. `cp include/secrets.h.example include/secrets.h` and enter your WiFi
2. `pio run -t upload` (first time over USB-C)
3. Later updates: OTA, hostname `esp32cam-katze`
4. Test the stream: `ffplay -rtsp_transport tcp rtsp://<esp-ip>:554/mjpeg/1`

## Frigate

- Merge `frigate-snippet.yaml` into your `config.yaml`. The ESP's RTSP
  server handles only ONE session, so the stream goes through go2rtc
  restream — Frigate, recording and live UI all feed from that single
  connection.
- Draw the `becken` zone exactly on the sink in the Frigate UI, so a cat
  lounging on the toilet lid next to it doesn't trigger.
- No `hwaccel_args` for this camera — VAAPI is for H.264/H.265, MJPEG
  decodes cheaper on CPU.

## The `dog` thing

My Maine Coon is apparently too big to be a cat: COCO occasionally
classifies him as `dog`, confidently. Since there's no dog in this
household, the config simply tracks `dog` too (with a higher score
threshold so human legs don't count). If you have an actual dog, remove
that part.

## Home Assistant

`ha-automation.yaml` contains the helpers (`input_boolean` master switch,
`input_number` for the safety limit) and the automations: valve opens when
a cat is in the zone, run-on delay after the cat leaves (retriggers on
every detection update via `mode: restart`), a hard safety cutoff in case
Frigate decides a towel is a cat at 3 am, and instant close when the
master switch goes off — useful when you're brushing your teeth and don't
want an audience-activated faucet.

## Known limits

- MJPEG means more CPU on the Frigate side than H.264 — fine for one camera.
- Micro-RTSP serves a single client session (go2rtc restream solves it).
- Weak WiFi drops frames; the Freenove board has a U.FL connector for an
  external antenna if needed.
- No IR — at night the cats need some ambient light, or Coral sees nothing.
