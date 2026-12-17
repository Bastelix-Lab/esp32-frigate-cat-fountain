# Smart Cat Fountain: ESP32-S3 cam + Frigate + Home Assistant

[Deutsche Fassung](README.de.md)

My two cats only drink from the bathroom faucet, and I kept forgetting to
close it. A PIR sensor couldn't tell a cat from a human, so the tap also
opened for me. Now a camera recognizes the cats and the faucet opens only for
them.

The story behind it:
https://bastelix-lab.com/en/blog/smarte-katzentraenke-frigate-esp32

## How it works

```
ESP32-S3 + OV5640 ──MJPEG/RTSP──► Frigate + Coral TPU ──MQTT──► Home Assistant ──Zigbee──► valve
```

- Frigate sees a cat in the `becken` (sink) zone, Home Assistant opens the valve.
- Two minutes after the last detection the valve closes again.
- The automation is active from 5 am to 11 pm.
- Bathroom door closed means camera off: a door contact switches the plug in
  front of the camera's power supply.

## Files

| File | What it is |
|------|-----------|
| `src/main.cpp`, `platformio.ini` | Camera firmware (PlatformIO): MJPEG over RTSP, autofocus, OTA, status over MQTT |
| `include/secrets.h.example` | Copy to `secrets.h`, enter WiFi and MQTT |
| `frigate-snippet.yaml` | go2rtc stream, camera and zone for Frigate (running on 0.18) |
| `ha-automation.yaml` | The automation for the valve |
| `ha-kamera-privacy.yaml` | Camera off when the bathroom door is closed |

Comments in the files are in German.

## Hardware

- Freenove ESP32-S3 WROOM CAM (8 MB flash, 8 MB PSRAM) with OV5640 sensor
- Sonoff SWV Zigbee water valve, any valve Home Assistant can switch will do
- Coral USB Accelerator for Frigate
- Door contact and a smart plug for the camera's power supply

## Setup

1. `cp include/secrets.h.example include/secrets.h` and enter your values.
2. First flash over USB: `pio run -e freenove_esp32s3 -t upload`.
   Later over WiFi: `pio run -e freenove_esp32s3_ota -t upload`.
3. Test the stream: `ffplay -rtsp_transport tcp rtsp://ESP-IP:554/mjpeg/1`.
4. Merge `frigate-snippet.yaml` into your Frigate config and draw the `becken`
   zone on your own sink.
5. Add both `ha-*.yaml` files to Home Assistant and replace the entity names.

## Good to know

- **The `dog` thing:** Frigate often takes my Maine Coon for a dog, so the
  config tracks `dog` too. If you have an actual dog, remove it.
- **No separate time limit:** as long as Frigate keeps reporting a cat, the
  water keeps running. Add a maximum run time if you need one.
- **Camera off means power off:** on this board the sensor's reset lines aren't
  connected. Once switched off in software, the camera only comes back after a
  power cycle, hence the plug. After switching on, it takes a few minutes until
  Frigate has a picture again.
- **One connection only:** the ESP serves a single RTSP client. Frigate goes
  through go2rtc, so close `ffplay` after testing.
- **No infrared:** the camera needs some light at night.

## License and custom work

Private, noncommercial use is allowed (PolyForm Noncommercial 1.0.0, see
[LICENSE.md](LICENSE.md)). Commercial use only by arrangement. No warranty,
build at your own risk. Versions published before 16 December 2026 were
released under the MIT license.

Required Notice: Copyright (c) 2026 Mike Sobczinski (https://bastelix-lab.com)

I do not sell finished devices or kits. If you need something adapted to your
own setup, you can find me on Fiverr: https://www.fiverr.com/bastelixiot
