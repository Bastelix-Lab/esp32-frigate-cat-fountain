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
| `src/main.cpp` | PlatformIO firmware: MJPEG over RTSP (port 554), OTA, OV5640 autofocus, MQTT privacy switch |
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
a cat is in the zone (active from 6 am to 11 pm), two-minute run-on after
the last detection (retriggers on every update via `mode: restart`), a hard
safety cutoff in case Frigate decides a towel is a cat, and instant close
when the master switch goes off — useful when you're brushing your teeth
and don't want an audience-activated faucet.

## Switching the camera off (it's a bathroom)

Use a smart plug in front of the power supply. Not MQTT, not a software
switch — a plug. Two reasons, one of them the hard way.

**You cannot turn this camera back on in software.** On the Freenove board
`pin_pwdn` and `pin_reset` are both `-1`: the OV5640's reset lines aren't
wired to the ESP. Call `esp_camera_deinit()` and the sensor is gone for
good — `esp_camera_init()` won't bring it back, and neither will
`ESP.restart()`, because a reboot never removes power from the sensor.
Port 554 reopens, the RTSP server accepts connections, and not a single
frame arrives. Frigate sits at 0 fps until someone power-cycles the thing.
I tested this on hardware before removing the switch again. If your board
does wire up PWDN, this may work for you — mine doesn't.

**A plug is also the only version you can prove.** The red LED sits on the
power rail, so no firmware can turn it off. Guests get told "the camera has
no power" and can see it. A `person`-detection scheme can't offer that: the
camera has to stay on to notice the person, which is exactly what you're
trying to avoid, and you can't demonstrate it to anyone.

So the firmware only reports over MQTT, it doesn't listen:

| Topic | Payload |
|-------|---------|
| `katzentraenke/cam/available` | LWT, `online` / `offline` |
| `katzentraenke/cam/diag` | every 60 s: uptime, heap, PSRAM, RSSI |

The diagnostics earn their keep: when Frigate was stuck at 0 fps, that topic
showed the camera itself was perfectly healthy (`heap 184 KB, rssi -37`),
which pointed at the restarting ffmpeg process instead.

Whatever triggers the plug, mind the trigger itself. A 24 GHz mmWave
presence sensor will not do. I measured mine against 10 days of Frigate
events — it fired on 59 % of the *nighttime* cat visits, when no human is in
the room. Those sensors see cats just fine, so gating the camera on one
would starve the fountain. What works is a door contact: only humans open
the door, the cats use the flap in it. That splits human from cat
physically rather than statistically. `ha-kamera-privacy.yaml` has the
automations.

Expect roughly 40–100 s from power-on until Frigate has its stream back:
the ESP boots, then go2rtc has to reconnect. Micro-RTSP only serves one
session at a time, so ffmpeg may need a couple of attempts.

## Known limits

- MJPEG means more CPU on the Frigate side than H.264 — fine for one camera.
- Micro-RTSP serves a single client session (go2rtc restream solves it).
- Weak WiFi drops frames; the Freenove board has a U.FL connector for an
  external antenna if needed.
- No IR — at night the cats need some ambient light, or Coral sees nothing.

## License and custom work

Private, noncommercial use is allowed (PolyForm Noncommercial 1.0.0, see
[LICENSE.md](LICENSE.md)). Commercial use only by arrangement. No warranty,
build at your own risk. Versions published before 16 December 2026 were
released under the MIT license.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

I do not sell finished devices or kits. If you need something adapted to your
own setup, you can find me on Fiverr: https://www.fiverr.com/bastelixiot
