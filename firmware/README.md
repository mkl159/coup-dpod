# Firmware

This is version 11.

| File | What it is |
|---|---|
| `release/pod.bin` | First installation, over USB, at address `0x0` |
| `release/mise_a_jour.bin` | Update of all the pods over Wi-Fi, from the phone page |
| `pod/pod.ino` | The program, the same in every pod |
| `page_src.html` | The phone page, written in French. `python3 assemble.py` adds the other languages, compresses it with `icone.png`, and writes `pod/page.h` |
| `langues.txt` | The same sentences in English and Spanish |
| `host/` | A small fake ESP32 that lets the same program run in a browser or in Node |
| `banc.mjs`, `banc_charge.mjs` | Automatic checks: `node banc.mjs reflexe`, `node banc_charge.mjs ensemble` |
| `pods.wasm` | The program, compiled for the browser and for the checks |
| `res_neuf.wasm`, `anciens/v9.wasm` | A pretend newer version and the real version 9, to check updates and mixed sets |

## Install

**In the browser (Chrome or Edge on a computer).** Open [esptool-js](https://espressif.github.io/esptool-js/), connect, choose `pod.bin`, address `0x0`, program.

**From a terminal.**

```bash
pip install esptool
esptool --chip esp32c3 write_flash 0x0 release/pod.bin
```

**On a Mac.** Double-click `release/install-mac.command`.

Unplug the battery first, and use the USB socket of the ESP32, not the charging socket at the edge. If the chip isn't found, hold BOOT while plugging in, or try another cable: many only charge.

## Update

**From version 9 or later.** On the phone page, open Settings, “Update the pods”, and choose `mise_a_jour.bin`. The master sends it by radio to every pod that is switched on, then updates itself last. A pod that was off can catch up later, from the same place. If a new program crashes at start-up, the chip goes back to the old one.

**From version 8.** Install `pod.bin` once over USB, because the memory layout has changed. This erases the settings and scores kept in that pod.

## Build

Board `ESP32C3 Dev Module`, options `USB CDC On Boot: Enabled`, `Flash Size: 4MB`, `Flash Mode: DIO`, `Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA)`; esp32 core 4.0; Adafruit NeoPixel 1.16. The program fills 65 % of its slot.

Raise `VERSION` in `pod.ino` for each new program: the master pod uses it to spot pods left on an older one.

## Try it without a pod

A bare ESP32-C3 SuperMini is enough. Hold BOOT for 3 seconds to make it the master, join the Wi-Fi `Coup d'Pod` (password `tasdupod`) and open `http://192.168.4.1`. Its blue LED replaces the ring and the BOOT button replaces the tap.

The phone page speaks English, French and Spanish. It is written in French in `page_src.html`; the two other languages are in `langues.txt`, and `python3 assemble.py` stops and shows you any sentence that has no translation yet. Corrections from native speakers are welcome. The comments in the code are in French.
