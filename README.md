# ESP32-printer label printer - ESP32 side
Enables a printer to be wireless and work on wifi.

> **NOTE**: ⚠ VIBE CODED ⚠

For receiving print jobs from catourne.ch user space and sending it to a **Brother PT-P700**.

See [PROTOCOL.md](PROTOCOL.md) for the API the backend must provide.

## Supported printers

Tested only with the **Brother PT-P700** (USB `04f9:2061`). The firmware accepts only that USB ID; anything else shows up as `UNSUPPORTED_DEVICE`.

Untested, but other P-touch models with the same raster command set and 32-byte status should work after changing `PID` in [src/printer.h](src/printer.h): PT-P750W (`2062`), PT-E550W (`2060`), PT-H500 (`205e`), PT-E500 (`205f`), PT-D600 (`2074`), PT-P710BT (`20af`). Wireless models may need their P-Lite/EL switch off, like the PT-P700. Larger models (e.g. PT-P900 series, 36 mm) use different commands and won't work as-is.

## How it works

```text
Ça Tourne editor ──▶ backend (catourne.ch) ◀── HTTPS ── ESP32-S3 ── USB ──▶ PT-P700
```

The ESP is deliberately dumb. The backend does everything else: permissions, label rendering, rasterizing and encoding to the PT-P700 byte stream, the queue. The ESP only fetches a finished command stream and sends it to the printer byte for byte, so a new label design never needs a reflash.

- **No inbound connections.** The ESP only makes outgoing HTTPS requests (heartbeat, long-poll for jobs), so it works behind any NAT or guest Wi-Fi with no port forwarding.
- **Probe without printing.** Every print button asks the backend "can I print right now?" first. The backend answers from the latest heartbeat alone (`ESP_OFFLINE` after 60 s of silence, `PRINTER_OFFLINE`, `PRINTER_BUSY`, `PRINTER_ERROR`, `WRONG_TAPE` width, a `WRONG_TAPE_COLOR` warning), so nothing reaches the printer.
- **Same-network check.** The backend stores the public IP each heartbeat comes from and compares it with the browser's. The browser can't claim to be local. A different IP is not a hard refusal: the editor asks "print anyway?" (once a day), because a phone off the warehouse Wi-Fi is usually a mistake but not always. Per printer it can be switched off (`requireLocal: false`).
- **Tape colour check at print time.** Heartbeats can lag a few seconds behind a tape swap, so the job lists the allowed tape colours (`X-Tape-Colors`) and the ESP reads a fresh printer status right before printing. Wrong tape: nothing is printed and the job fails with `WRONG_TAPE_COLOR`.
- **Never printed twice, never lost.** The ESP claims a job before printing and prints only after the backend accepts the claim. A job counts as `printed` only when the printer itself reports "printing completed", not when the bytes are sent. Anything uncertain ends as `failed` (`UNCONFIRMED`, `LOST`) and is never retried automatically; a person decides.

## Firmware

PlatformIO + Arduino-ESP32 3.x (ESP-IDF 5.4), board ESP32-S3-DevKitC-1.

- `src/printer.*` – PT-P700 over the S3's USB OTG port in host mode (ESP-IDF USB host library): hotplug, status request `ESC i S`, sending jobs, waiting for "printing completed".
- `src/backend.*` – HTTPS client (TLS verified against the built-in root CA bundle): heartbeat, long-poll for jobs, claim/report.
- `src/config.*` – loads `/config.json`.
- `src/updater.*` – installs `firmware.bin` from GitHub on boot, see [Updates](#updates).
- `src/main.cpp` – main loop: heartbeat every 15 s and on printer changes, then fetch → check printer → claim → print → report. A separate task checks the printer over USB every second for the LED.

## Credentials / config

Settings live in `data/config.json` (git-ignored), which is flashed into the LittleFS partition separately from the firmware. You can change Wi-Fi or the token without rebuilding:

```sh
pio run -t uploadfs                        # flash config
pio run -t upload                          # flash firmware
pio device monitor
```

The ESP reads its own flashed copy, so run `pio run -t uploadfs` after **every** change to `data/config.json` (a config-only change needs no firmware upload). `config.example.json` is just the template and never reaches the ESP. Close the serial monitor first, as the upload needs the same port.

If `pio` is not found, use `~/.platformio/penv/bin/pio` or add that folder to your `PATH`.

`wifi` is a list of `{ssid, password}`; the strongest known network in range is used, and the ESP reconnects to whichever is available.
> Be aware that this ESP can only connect to 2.4GHZ networks! No 5G allowed!

`token` is the device secret that the backend issues for this `printerId`.

The loader takes any `fs::FS`. To read the config from an SD card instead, replace `LittleFS` in `setup()` with `SD` (plus `SD.begin(csPin)`).

## Updates

Like the screen, the printer takes its software from this repo. Every `pio run` copies the build to `firmware.bin` in the repo root ([tools/copy_firmware.py](tools/copy_firmware.py)): commit it together with the code. On every boot, once on Wi-Fi, the ESP reads the header of `firmware.bin` on GitHub (`main`). If that build changed since its last check, it downloads it over HTTPS into the other app partition (OTA) and restarts. The config in LittleFS stays as it is. So a push reaches the printer at its next power-on (GitHub's raw files may lag up to 5 minutes).

- Build right before committing, so `firmware.bin` matches the code.
- A build flashed over USB stays until `firmware.bin` changes on GitHub, so testing on the desk works. The very first boot only notes GitHub's build.
- A firmware that crashes at boot or never reaches Wi-Fi can't update itself any more: flash a fixed one over USB.
- The repo must stay public, as the ESP downloads without a login.

## Testing without the backend

`tools/mock_backend.py` (Python 3, no dependencies) stands in for the backend on your LAN: it logs every heartbeat (printer connected/ready, tape, error) and job report, so you see the printer state over Wi-Fi without a serial cable.

```sh
python3 tools/mock_backend.py   # prints the URL to put into "server" in data/config.json, then uploadfs
```

Press Enter to queue a test label (type a number first, e.g. `2` + Enter, for a multi-label job), or drop a `.bin` PT-P700 command stream into `tools/jobs/`. Finished jobs move to `tools/jobs/done/` with the result in the file name. No auth, no TLS: for testing only.

## Status LED

The on-board RGB LED shows the current state:

| LED | Meaning |
|---|---|
| Blue, slowly fading in and out | Ready, waiting for a print job |
| Red, blinking fast | No Wi-Fi or backend unreachable (also while booting) |
| Green, static | Print job received, printing |
| Green, 3 quick blinks | Job printed |
| Yellow, static | Printer problem anyone can fix: off/unplugged, no or wrong tape, cover open, … |
| Red, static | Backend rejected a request (e.g. bad token), job too large or invalid config |

Printer states (blue/yellow) follow the printer within about a second. Red is cleared by the next successful heartbeat (every 15 s).

## Wiring

```text
 AC-DC 230v to 12V
        │ barrell jack
        ▼
Barrel jack in case
        │
        ▼
    12→5V buck
        │
        │ wires to usb c
        ▼
    POWER BANK
  INIU P41 USB-C
        │ usb-c to usb-c
        ▼
Joy-it COM-ZY12PDN
    set to 12 V
        │
        │      wires to 
        │     barrel jack
        ├─────────────────────▶ Brother PT-P700
        │                       Draws up to 12 V / 2 A
        │                               ▲
        │                               │ USB A to USB mini
        └───▶ 12→5V buck ────▶ ESP32 ───┘
                          with USB A port
```

## Hardware notes

- **Board:** Espressif **ESP32-S3-DevKitC-1-N8R8**. Its native USB (GPIO19/20) goes straight to its own port, separate from the serial chip.
- **Board to avoid:** single USB-C boards with an onboard USB hub (e.g. Waveshare ESP32-S3-DEV-KIT with CH334F + CH343). The hub is hard-wired to GPIO19/20, so USB host fails: the printer endlessly reconnects while the USB-C is plugged in and is never detected without it.
- **Native USB pins:** the S3's USB OTG PHY sits on fixed pins: **GPIO19 = D−**, **GPIO20 = D+**. To use a USB-A socket instead of the DevKit's "USB" port, wire it directly:

  | USB-A pin (wire color) | ESP32-S3 |
  |---|---|
  | 1 VBUS (red) | 5 V |
  | 2 D− (white) | GPIO19 |
  | 3 D+ (green) | GPIO20 |
  | 4 GND (black) | GND |

- **Ports:** plug the printer into the micro-USB port labelled **"USB"** (OTG). Serial logs are on the **"UART"** port.
- **5 V for the printer:** the "USB" port gets no VBUS when the board is powered via its 5V pin. Bridge the Schottky diode labelled **"SL"** next to that port with a tiny wire. Afterwards don't plug a computer into the "USB" port while the board is powered from the buck, as the 5 V would feed back into it.
- **On-board RGB LED:** GPIO48 on DevKitC-1 v1.0, GPIO38 on v1.1. The firmware drives both, so it works on either.
- **PT-P700:** set the P-Lite/EL switch **off**. In P-Lite mode the printer appears as a different USB device (`UNSUPPORTED_DEVICE`). Also disable auto power-off, otherwise the printer eventually disappears (`NOT_CONNECTED`).

## Credits
Inspired by [LabelSis](https://github.com/aalarchiv/labelsis) by aalarchiv (MIT), an ESP32 USB-host print server for the PT-P700 family.

## License
This is published under the [GNU GPLv3](COPYING) license.
