# Build a pod

[Version française](montage.md) · [Parts list](parts.md)

Expect 36 to 60 solder joints, depending on whether your modules already have their pins. Build **one pod first**, up to the test, before starting the others. The labels on the pictures are in French; the numbers match the ones printed on the board.

![Exploded view](../images/02_vue_eclatee.jpg)

## 1. Print

The files are on [Printables](https://www.printables.com/). Start with `essai_joints.stl`: the two 90 × 5 O-rings must sit tight on it. Then the base and the bridge in dark PETG, and the lid in clear PETG.

0.2 mm layers, 4 walls, 100 % infill, no supports. Print the lid slowly (25 to 30 mm/s) with little cooling: the clearer it is, the better the colour shows.

## 2. Solder the four modules

Iron at 350 °C, ventilated room, glasses on. Heat the pin **and** the ring for 2 seconds, feed the solder from the side opposite the iron, remove the solder, then the iron.

| Heat | Feed | Remove |
|---|---|---|
| ![](../images/g1.jpg) | ![](../images/g2.jpg) | ![](../images/g3.jpg) |

Follow the order of the numbers printed on the board.

### ① GY-291, the tap sensor

Pin header in row ①, short side towards the board, module on top, chips facing up. The names face each other: GND to GND.

| Place | Solder underneath, 1 then 2 | Solder on top |
|---|---|---|
| ![](../images/gy_pose.jpg) | ![](../images/gy_dessous.jpg) | ![](../images/gy_dessus.jpg) |

Trim the pins to 2 mm. Stick a small piece of 3 mm foam between the module and the board, where it says "CALE TPU".

### ② ESP32-C3, the brain

Its USB socket faces the battery slot. Keep the area marked "ANTENNE" clear.

| Place | Solder underneath, two corners first | Solder on top |
|---|---|---|
| ![](../images/esp_pose.jpg) | ![](../images/esp_dessous.jpg) | ![](../images/esp_dessus.jpg) |

### ③ Male magnetic connector, under the board

Let the two halves snap together first and mark **the same end** of both with a pen. Skip this and your pods may push each other away. The male half (spring contacts) goes underneath, mark on the side of the white dot.

| Mark | Place underneath | Solder from above |
|---|---|---|
| ![](../images/aimant_marque.jpg) | ![](../images/aimant_pose.jpg) | ![](../images/aimant_soude.jpg) |

Three seconds per pin at most, with a pause between pins: heat weakens the magnets.

### ④ Vibration motor

Stick it in its circle, pass the two wires through, solder underneath. Either way round is fine.

![](../images/vibreur.jpg)

## 3. Prepare the two cables

### The battery

> **The only dangerous step.** The two wires must never touch. Solder on the tabs, never on the cell. One wire at a time, with the other one insulated. If the cell gets hot, swells or smells, put it outside on tiles.

| Red on +, black on − | Insulate, then fold the tab | Check before plugging in |
|---|---|---|
| ![](../images/pile_souder.jpg) | ![](../images/pile_plier.jpg) | ![](../images/pile_prise.jpg) |

With its tabs folded, the cell is 69 mm long at most. Multimeter, red probe on the red wire: between +3 and +4.2 V. Many ready-made cables are reversed: the red wire must land on the side of the printed +.

### The lid connector

The female half (flat contacts) goes on the 4-pin cable, shortened to 6 cm. The two outer wires are 5 V, the two inner ones ground. Don't cross them.

![](../images/aimant_haut.jpg)

## 4. Test before closing

1. **Nothing plugged in.** Multimeter in beep mode, black probe on GND, red on 5V, BAT, 4.3V, then 3V3: no continuous beep.
2. **Flash the ESP32**, battery unplugged, through its own USB socket. You can't reach it once the battery is in. See [`firmware/`](../firmware).
3. **Plug the battery into J1.** Green: all good. Blue: all good, and it's the master. Red: check the GY-291 joints. Nothing: plug a USB-C cable into the edge socket for a second, because the battery protection waits for that first charge.
4. **Tap 5 times, fast.** Rainbow and vibration: everything works.
5. **Plug in the charger.** Red light: charging. Green: full.

| Multimeter | The right USB socket |
|---|---|
| ![](../images/multimetre.jpg) | ![](../images/programmer.jpg) |

## 5. Close the pod

Unplug the battery first.

1. **1 mm foam** in the three cradles of the base, on the back of the lid connector, and one washer on each of the 4 screw holes of the board.
2. **The board.** USB socket into its window first, then lower the rest. The connector sits flush under the base.
3. **The battery** in its slot, + to the right when the USB socket is at the top. 2 mm foam at each end, against the stops of the lid.
4. **The black foam**, 64 × 30 mm, 1 mm thick, on top of the battery. It holds it and hides it.
5. **The female connector** in the lid, contacts facing out, your mark on the same side as the other one. The bridge pushes it into place.
6. **Plug** the connector into J2, then the battery into J1 last. No wire over the battery or the LEDs.
7. **Four M3 × 16 screws**, crosswise, until they touch. Don't force them.
8. **The O-rings.** One 90 × 5 at the bottom, one at the top, the 85 × 3 in the groove on top. They are stretched; if one moves, add a few dots of silicone glue.

## 6. Play

1. Switch on a single pod. Tap it 10 times, fast: it becomes the **master**.
2. Wake the others with a tap. They find it on their own.
3. Scan code 1 under a pod (Wi-Fi), then code 2 (the page). By hand: network `Coup d'Pod`, password `tasdupod`, address `http://192.168.4.1`.
4. Without a phone: 3 quick taps, then one tap per game, then wait 3 seconds.

To charge, stack the pods with their USB sockets on the same side and plug in one cable. Above 5 pods, plug it into one in the middle. Keep metal away from the contacts on top.

## It doesn't work?

| What you see | Check |
|---|---|
| Red at start-up | SDA, SCL, VCC and GND joints of the GY-291 |
| It vibrates but stays dark | Pins 10 and 20 of the ESP32; 4.2 to 4.5 V on the 4.3V point |
| The light stops halfway round | The first dark LED, or the one just before |
| Nothing at all | Direction of J1, then 3 to 4.2 V on BAT, then 3.3 V on 3V3 |
| Taps do nothing | INT1 of the GY-291 and pin 3 of the ESP32 |
| The computer can't see the ESP32 | Another cable, or hold BOOT while plugging in |

Still stuck? [Open an issue](../../../issues) with a photo.
