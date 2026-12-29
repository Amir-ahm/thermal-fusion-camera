# Parts list

Everything you need for one camera. We bought the parts at Amazon UK in November 2026. The prices are from that time and only a guide. The whole list came to about £240, because most small parts are sold in packs. What goes into one camera is worth much less, and you may have some of it already.

- **Need** is what goes into one camera. **Pack** is what you get for the price.
- We have no connection with these shops and earn nothing from the links.
- The links were checked in December 2026.

If a link is dead or shows something else, look at [When a link is gone](#when-a-link-is-gone). It says which property of each part really matters.

## Main parts

| Part | What it does | Need | Pack | About | Buy this |
|---|---|---|---|---|---|
| Main board | Runs the program, reads both sensors, draws the screen | 1 | 1, with USB cable | £18 | [Freenove ESP32-S3 camera board, 8 MB flash](https://www.amazon.co.uk/dp/B0BMQ8F7FN) |
| Heat sensor | Measures heat at 32 x 24 points | 1 | 1, with cable | £59 | [SEENGREAT MLX90640](https://www.amazon.co.uk/dp/B0BFX2W1JG), the one with **55°** field of view |
| Night camera | Sees the infrared light of the night lights | 1 | 1 | £20 | [OV2640 camera, 21 mm ribbon](https://www.amazon.co.uk/dp/B0HLFXFSJG), choose **"160 Degree 850nm"** |
| Screen | Shows the picture and the temperatures | 1 | 1 | £17 | [4.0" SPI display, ST7796S, 480 x 320](https://www.amazon.co.uk/dp/B0C5W2B6D5), choose **"Without touch"** |

The main board comes with a camera of its own and a memory card. The camera is only used for the first tests on the table. Keep the card out of the board: the screen uses the same pins.

## Power

| Part | What it does | Need | Pack | About | Buy this |
|---|---|---|---|---|---|
| Battery | Runs the camera | 1 | 2 | £19 | [Vapcell M35A, 18650, 3500 mAh, flat top](https://www.amazon.co.uk/dp/B0HJP77RWC) |
| Battery holder | Holds the battery, has two wires | 1 | 5 | £6 | [Holder for one 18650, with leads](https://www.amazon.co.uk/dp/B0BZ4KKZBR) |
| Charger | Charges the battery from USB-C and protects it | 1 | 10 | £6 | [TP4056 with USB-C and protection](https://www.amazon.co.uk/dp/B08DQXPNR1) |
| Booster | Turns the battery's 3 to 4.2 V into steady 5 V | 1 | 5 | £7 | [MT3608, adjustable](https://www.amazon.co.uk/dp/B0C5HXZ6HT) |
| On/off button | Stays in when pressed, press again to release | 1 | 3 | £7 | [12 mm **latching** button with wires](https://www.amazon.co.uk/dp/B08L484J7W) |

## Small parts

| Part | What it does | Need | Pack | About | Buy this |
|---|---|---|---|---|---|
| Trigger | Changes the mode, holds the picture | 1 | 5 | £7 | [12 mm **momentary** button with wires](https://www.amazon.co.uk/dp/B08L49F7DV) |
| Night lights | Light that you can't see but the night camera can | 2 | 100 | £9 | [Chanzon infrared LEDs, 5 mm, 850 nm](https://www.amazon.co.uk/dp/B01BVGIZIU) (see the note below) |
| Transistor | Lets a pin of the main board switch the night lights | 1 | 25 | £5 | [2N2222, TO-92](https://www.amazon.co.uk/dp/B07P5VJPRX) |
| Resistors | 100 or 150 ohm (see the note below) limits the current of the night lights, 1 kilohm drives the transistor, two of 100 kilohm measure the battery | 4 | 1475 | £11 | [Miuzei kit, 52 values](https://www.amazon.co.uk/dp/B0B2CY3SW3) |
| Screws | 4 for the front plate, 4 for the back cover | 8 of M3 x 12 | 300 | £6 | [M3 socket-head kit, black](https://www.amazon.co.uk/dp/B08YXL3P7D), choose **"M3 black 300"** |
| Jumper wires | Plug-on wires between the boards | about 20 | 120 | £7 | [ELEGOO, 20 cm, mixed](https://www.amazon.co.uk/dp/B01EV70C78) |
| Thick wire | The power line from the charger to the booster and on | about 1 m | 2 x 2.5 m | £4 | [Silicone wire, **22 AWG**, red and black](https://www.amazon.co.uk/dp/B0FR3PJHF1) |
| Heat-shrink tube | Covers every soldered joint | a few pieces | 600 | £6 | [Eventronic kit, 12 sizes](https://www.amazon.co.uk/dp/B071D7LJ31) |
| Foam tape | Holds the charger and the booster in the case | about 20 cm | 3 m | £7 | [3M 1600T, 19 mm wide](https://www.amazon.co.uk/dp/B0C7CPRQYH) |

**About the night lights:** the pack we used is no longer sold in this version. Its page now shows an infrared *receiver*, which gives no light at all. The LEDs linked above have the right values by their description (5 mm, 850 nm, 1.4 to 1.6 V, 20 mA), but we have not used them ourselves. Take a **150 ohm** resistor for them: a little darker, but safe. The pictures and the guide show 100 ohm for our own LEDs, which may carry 30 mA. With 100 ohm the current is about 20 mA and can be a little more.

## Tools from the same shop

| Tool | What for | About | Buy this |
|---|---|---|---|
| Hot-glue gun | Fixes the sensors, the holder and the screw of the booster | £7 | [KATSU 20 W with 12 sticks](https://www.amazon.co.uk/dp/B0BRS8RKRB) |
| Hex key 2.5 mm, ball end | Turns the M3 screws | £4 | [Long key](https://www.amazon.co.uk/dp/B0D4HRGKJY), choose **"2.5mm"** |

## Not from this list

You also need these. Any make will do.

- **3D printer and PLA filament:** about 170 g in all. We used about 110 g of white and 60 g of light blue.
- **Soldering iron and solder.**
- **Multimeter** that measures DC volts, beeps when two points are connected and has a diode test (for the transistor). You can't build this camera safely without one, because the booster must be set to 5.0 V.
- **Small flat screwdriver** for the screw of the booster.
- **Side cutters, small pliers** and something to strip wires.
- **Insulating tape,** and a lighter or a hot-air gun for the heat-shrink tube.

## Only for the bench

| Part | What it does | Need | Pack | About | Buy this |
|---|---|---|---|---|---|
| Camera extension | Lets you hold the night camera away from the main board while you test it on the table | 0 or 1 | board and 20 cables | £10 | [24-pin extension board with flat cables, 150 mm, "A Type"](https://www.amazon.co.uk/dp/B0BCG2N25J) |

The finished camera does not contain it. The night camera sits directly on the main board, and its own short ribbon reaches the socket.

## In case you need it

| Part | What it does | Need | Look for |
|---|---|---|---|
| Capacitor | Makes thin lines in the picture weaker on battery power | 1, or 5 small ones | One electrolytic capacitor of **470 µF, 16 V or 25 V, "low ESR"**, or five of 100 µF, 16 V or more, for example from a starter kit |

We have not used it in our own camera. When it helps and how to connect it is in [step 18](../docs/BUILD.md#18-in-case-you-need-it-a-capacitor-against-lines) of the building guide.

## When a link is gone

Shops change their pages. These are the properties that matter. Measure a part before you print the case, if it is not the one from the list.

| Part | Look for |
|---|---|
| Main board | ESP32-S3 with **8 MB flash and 8 MB PSRAM**, a 24-pin camera socket, two rows of 20 pins. The pins of the camera must be the ones in the program. For the case: board 27.8 mm wide, 57 mm long with the antenna |
| Heat sensor | **MLX90640 with 55°** (55° x 35°), not 110°. I2C connection. For the case: metal can 9.2 mm wide, standing 12 mm above a board of 20 x 18 mm |
| Night camera | **OV2640 without infrared filter**, sold as "850 nm" or "night vision", 160° lens, **24-pin ribbon of 21 mm**. For the case: lens 10 mm wide. A normal OV2640 has a filter that keeps the light of the night lights out |
| Screen | 4.0", 480 x 320, SPI, controller **ST7796S**, **without touch**. It must take 5 V at VCC, 3.3 V signals, and 3.3 V at the pin LED. For the case: board 108 x 62 mm, holes 102 x 55 mm apart |
| Battery | **Rechargeable lithium-ion cell, 18650, flat top, 65 mm long**, 3.6 or 3.7 V, charged up to **4.2 V**, that allows at least 1 A of charging current. Not LiFePO4 (3.2 V): the charger would overcharge it. No used or rewrapped cells. Buy it from a shop you trust |
| Battery holder | For one 18650, with wires. For the case: 76 x 21 x 20 mm with the battery in |
| Charger | **TP4056 with protection**, with the four pads B+, B-, OUT+ and OUT-, and a USB-C socket. For the case: 25 x 17 mm |
| Booster | **MT3608 with an adjusting screw.** For the case: 37 x 17 x 6 mm |
| Buttons | 12 mm thread, two wires. One **latching** (on/off), one **momentary** (trigger). For the case: not longer than 20 mm behind the wall |
| Night lights | Infrared LEDs, **5 mm, 850 nm, emitter** (also called transmitter), about 1.5 V and 20 mA. Not 940 nm, not a receiver |
| Transistor | 2N2222 in the small black TO-92 housing with three legs. The order of the legs differs between makers, so [test it](../docs/BUILD.md#7-night-lights) |
| Resistors | Any type of 1/4 watt |
