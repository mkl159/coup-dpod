<p align="right"><a href="README.fr.md">Lire en français</a></p>

![Coup d'Pod, reaction-light pods you print and build](images/01_couverture.jpg)

# Coup d'Pod

**A pod lights up. You hit it. Another one lights up somewhere else.** That's the whole game, and it is surprisingly hard to stop.

Coup d'Pod is a set of 1 to 16 wireless light pods for reflex games, sports drills and living-room duels. You print the case, a factory assembles the board, you solder four modules, and your phone becomes the scoreboard. There is no app to install, no account and no internet connection: the pod itself serves the page.

**[Play the demo in your browser](https://mkl159.github.io/coup-dpod/)** (it runs the real pod program, simulated) · **[Get the 3D files on Printables](https://www.printables.com/)** · **[Build guide](guide/build.md)**

> **Prototype.** The program runs on a real ESP32-C3, and an earlier version of the base has been printed. The first boards are on order: no complete pod has been assembled yet. If you build one now, build a single one first and [tell us how it goes](../../issues).

> The Printables page is being created: the direct link will replace the general one here.

## Why you'll want a stack of them

- **16 games**, alone or two players: Reflex, Red decoy, Memory, Bombs, Duel, Ping-pong, Quick draw, Relay…
- **8 of them need no phone.** Tap a pod three times, pick a game by tapping, play.
- **46 LEDs around the edge**, so you can see the colour from the side and from across the room.
- **One cable charges the whole stack.** Magnetic contacts pass the power from pod to pod, and the pods share it out by radio.
- **They know when they're unwell.** Low battery, weak signal, silent sensor: the pod says so with its light, the phone says why.
- **Your progress stays on your phone.** Reaction time, records, trophies.
- **Rubber O-rings take the knocks**, and you can swap them for another colour.

![The phone page: choose a game, play, check the pods](images/06_telephone.jpg)

## From files to first game

![Print, order, flash, play](images/08_du_fichier_au_jeu.jpg)

| Step | What you need | Where |
|---|---|---|
| 1. Print | Base, lid and bridge, in PETG, without supports | [Printables](https://www.printables.com/) |
| 2. Order the board | Gerbers, parts list, placement file | [`pcb/`](pcb) |
| 3. Buy the rest | Battery, modules, O-rings, foam | [Parts list](guide/parts.md) |
| 4. Solder and flash | One file over USB, the same for every pod | [Build guide](guide/build.md) and [`firmware/release/`](firmware/release) |
| 5. Play | Scan the code under the pod | Your floor |

## The board

![The round board with its 46 LEDs](images/07_la_carte.jpg)

Round, 90.4 mm, 2 layers, with a slot in the middle so the battery sits *in* the board and the pod stays 26.5 mm high. The factory mounts 143 parts, all on one side. You solder the ESP32-C3 SuperMini, the GY-291 motion sensor, a vibration motor and a magnetic connector.

| Block | Part |
|---|---|
| Brain and radio | ESP32-C3 SuperMini, ESP-NOW between pods, Wi-Fi access point for the phone |
| Hit detection | ADXL345 on a GY-291 module, tap interrupt |
| Light | 46 SK6812SMINI-ER on a dedicated 4.3 V boost supply |
| Charge | USB-C, TP4056, 120 or 375 mA chosen by the program |
| Protection | DW01A, resettable fuse, reverse-polarity transistor |

The full [schematic](pcb/schematic.pdf) and the [KiCad board](pcb/kicad) are included.

## The program

One Arduino sketch, [`firmware/pod/pod.ino`](firmware/pod/pod.ino), and one web page, [`page_src.html`](firmware/page_src.html), compressed into the chip. The same sketch also compiles to WebAssembly, which gives you two things:

- the [browser demo](https://mkl159.github.io/coup-dpod/), with up to 16 simulated pods;
- **278 automatic checks** that play the games, unplug pods in the middle of a round and drain the batteries.

```bash
cd firmware
node banc.mjs reflexe        # one group of tests; the names are in banc.mjs
node banc_charge.mjs ensemble
```

Measured on a real chip: the page opens in 0.14 s, and 499 requests in a row were answered without a loss.

To build it yourself: board `ESP32C3 Dev Module`, `USB CDC On Boot: Enabled`, esp32 core 4.0, library Adafruit NeoPixel 1.16. See [`firmware/README.md`](firmware/README.md).

## Please read before building

- It contains a **lithium-ion cell**. Check the polarity with a multimeter before plugging it in, never leave the charge unattended, and don't use a damaged cell.
- It is a DIY project for adults who solder. **It is not a certified toy** and must not be given to young children.
- Light in full sun, drop resistance and battery life (about 12 hours with 5 pods) are **calculated, not measured**.

## Licence

You may build it, change it and share it, **but not sell it**. Design files, images and guides: [CC BY-NC-SA 4.0](LICENSE-CC-BY-NC-SA-4.0.txt). Code: [PolyForm Noncommercial 1.0.0](LICENSE-CODE-PolyForm-Noncommercial-1.0.0.md). Details in [LICENSE.md](LICENSE.md). Want to sell some? Open an issue and let's talk.

*46 LEDs, 0 panic.*
