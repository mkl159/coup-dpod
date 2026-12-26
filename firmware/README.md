# Firmware

| File | What it is |
|---|---|
| `release/pod.bin` | First installation, over USB, at address `0x0` |
| `release/mise_a_jour.bin` | Update over Wi-Fi, from the phone page (Réglages) |
| `pod/pod.ino` | The program, the same in every pod |
| `page_src.html` | The phone page. `python3 assemble.py` compresses it into `pod/page.h` |
| `host/` | A small fake ESP32 that lets the same program run in a browser or in Node |
| `banc.mjs`, `banc_charge.mjs` | Automatic checks: `node banc.mjs reflexe` |

## Install

**In the browser (Chrome or Edge on a computer).** Open [esptool-js](https://espressif.github.io/esptool-js/), connect, choose `pod.bin`, address `0x0`, program.

**From a terminal.**

```bash
pip install esptool
esptool --chip esp32c3 write_flash 0x0 release/pod.bin
```

**On a Mac.** Double-click `release/install-mac.command`.

Unplug the battery first, and use the USB socket of the ESP32, not the charging socket at the edge. If the chip isn't found, hold BOOT while plugging in, or try another cable: many only charge.

## Build

Board `ESP32C3 Dev Module`, options `USB CDC On Boot: Enabled`, `Flash Size: 4MB`, `Flash Mode: DIO`; esp32 core 4.0; Adafruit NeoPixel 1.16. The program fills 94 % of its slot, so there is little room left.

Raise `VERSION` in `pod.ino` for each new program: the master pod uses it to spot pods left on an older one.

## Try it without a pod

A bare ESP32-C3 SuperMini is enough. Hold BOOT for 3 seconds to make it the master, join the Wi-Fi `Coup d'Pod` (password `tasdupod`) and open `http://192.168.4.1`. Its blue LED replaces the ring and the BOOT button replaces the tap.

The comments and the phone page are in French.
