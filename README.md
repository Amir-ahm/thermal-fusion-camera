# Thermal Fusion Camera

A handheld camera that sees heat and sees in the dark, in one picture. You can build it yourself from parts you order online and five 3D-printed ones.

![The camera from the front, from behind and from the side](docs/images/camera.jpg)

[![The film: what is inside the camera and what it shows](docs/images/intro.webp)](https://cdn.jsdelivr.net/gh/Amir-ahm/thermal-fusion-camera@main/docs/intro.mp4)

*The film, 70 seconds. [Play it with sound](https://cdn.jsdelivr.net/gh/Amir-ahm/thermal-fusion-camera@main/docs/intro.mp4).*

## Four modes

<table>
<tr>
<td width="50%" valign="top"><img src="docs/images/mode_fusion.png" alt="The mode FUSION" width="100%"><br><b>FUSION.</b> The night camera's picture, and whatever is warmer than its surroundings glows.</td>
<td width="50%" valign="top"><img src="docs/images/mode_thermal.png" alt="The mode THERMAL" width="100%"><br><b>THERMAL.</b> Heat as colours. The surroundings are blue, warm things go from orange to white.</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/images/mode_scan.png" alt="The mode SCAN" width="100%"><br><b>SCAN.</b> Sweep the camera over a scene. Every place it has measured keeps its colour, until the whole screen is filled. Here the scan has just begun.</td>
<td width="50%" valign="top"><img src="docs/images/mode_night.png" alt="The mode NIGHT" width="100%"><br><b>NIGHT.</b> The night camera alone, lit by two infrared lights that you can't see.</td>
</tr>
</table>

All four pictures show the same hand in a dark room, as the camera's program draws it. Heat is measured between the white corners.

## What it can and can't do

**It can** show what is warm, also in complete darkness, and read a temperature from close by.

**It can't:**

- show fine detail in the heat. The sensor has only 32 x 24 points. The sharp outlines come from the night camera.
- replace a thermometer. The maker of the sensor allows ±2 °C in the middle of the picture and ±3 °C at its edges. Far or small things read too low, because the measuring spot grows with the distance: about 6 cm at 1 m, 12 cm at 2 m. It must not be used for medical or safety decisions.
- see far in the dark. The two night lights are weak: we estimate 1 to 2 metres, and they light only a round spot.
- see heat through glass or measure shiny metal.
- give a perfectly clean picture on battery power. Faint horizontal lines remain, above all while you move. In case they disturb you, [a capacitor](docs/BUILD.md#18-in-case-you-need-it-a-capacitor-against-lines) may help.

## Specifications

| What | Value |
|---|---|
| Heat sensor | MLX90640, 32 x 24 points, 55° x 35° |
| Night camera | OV2640 without infrared filter, 160° lens |
| Night lights | 2 infrared LEDs, 850 nm, about 20 mA |
| Screen | 4.0", 480 x 320 |
| Speed | 13 to 14 pictures a second, 11 with Wi-Fi on, 7 when it is very dark |
| Main board | ESP32-S3 with 8 MB flash and 8 MB PSRAM |
| Battery | one 18650 cell, 3500 mAh, charged over USB-C. We have not measured how long a charge lasts |
| Size | 129 x 176 x 115 mm |
| Cost | about £240 for all packs (November 2026), much of it left over |

## What is inside

![All parts with their names](docs/images/parts.jpg)

The full list, with links to order from and what to look for if a link is gone: **[parts list](hardware/BOM.md)**.

![The whole circuit in one picture](hardware/wiring/00_overview.png)

One picture for each part of the circuit: **[wiring](hardware/wiring/README.md)**.

## 3D-printed parts to download

![The five printed parts with their names and files](docs/images/printed_parts.jpg)

**[Download all 3D files in one ZIP](https://github.com/Amir-ahm/thermal-fusion-camera/raw/main/hardware/enclosure/thermal-fusion-camera-3d-files.zip)**, or one by one:

| Part | For the 3D printer | For CAD programs |
|---|---|---|
| Head | [head.stl](hardware/enclosure/head.stl) | [head.step](hardware/enclosure/head.step) |
| Front plate | [front_plate.stl](hardware/enclosure/front_plate.stl) | [front_plate.step](hardware/enclosure/front_plate.step) |
| The name on it, in a second colour | [front_plate_label.stl](hardware/enclosure/front_plate_label.stl) | [front_plate_label.step](hardware/enclosure/front_plate_label.step) |
| Back cover | [back.stl](hardware/enclosure/back.stl) | [back.step](hardware/enclosure/back.step) |
| Sensor bar | [sensor_bar.stl](hardware/enclosure/sensor_bar.stl) | [sensor_bar.step](hardware/enclosure/sensor_bar.step) |
| Grip | [grip.stl](hardware/enclosure/grip.stl) | [grip.step](hardware/enclosure/grip.step) |

Click on an `.stl` file and GitHub shows it in 3D. The arrow at the top right downloads it. All files are turned the way they are printed and need no supports. The print settings are on the page [Case](hardware/enclosure/README.md#print-settings).

## How to start

1. Read the [building guide](docs/BUILD.md) once from start to end.
2. Order the parts from the [parts list](hardware/BOM.md).
3. [Load the program](docs/FIRMWARE.md#install) onto the main board.
4. Connect and test one part after the other on the table, with the [wiring pictures](hardware/wiring/README.md).
5. [Print the case](hardware/enclosure/README.md) and put everything in.
6. Line up heat and picture, and you are done. If something does not work, look into [troubleshooting](docs/TROUBLESHOOTING.md).

You need a soldering iron, a multimeter and a 3D printer. There is some soldering, but nothing tiny.

## Controls

| Button | What happens |
|---|---|
| **On/off button** (top left) | press for on, press again for off |
| **Trigger** (under the screen, for the thumb), short press | next mode: FUSION > THERMAL > SCAN > NIGHT |
| Trigger, held for about half a second | the picture stands still (HOLD, yellow frame); press again to go on |
| Trigger, held for 3 seconds | Wi-Fi on or off, for the computer |

Beside the picture you see the highest temperature (MAX), the one in the cross (SPOT), the lowest (MIN) and the battery level. A red frame means that something needs your attention. The [list of warnings](docs/TROUBLESHOOTING.md#words-on-the-screen) tells you what.

In SCAN, move slowly. If it says `LOST` and then `GO BACK`, point the camera at something you have already scanned, and everything is there again. For a new scan, click once through all modes.

## Safety

- The booster can arrive set to a voltage that destroys the other parts. Set it to 5.0 V before you connect anything.
- A lithium cell can burn if it is shorted, damaged or put in the wrong way round. Take it out while you solder. Charge with the camera off and stay near it.
- Never plug USB into the main board while the on/off button is on.

All rules with the reasons are at the top of the [building guide](docs/BUILD.md#rules-that-protect-you-and-the-parts). You build and use the camera at your own risk.

## What is where

| Folder | Contents |
|---|---|
| [firmware/ThermalFusionCam](firmware/ThermalFusionCam) | the program for the main board |
| [tools](tools) | a small PC tool: settings, saving pictures, updates |
| [hardware/BOM.md](hardware/BOM.md) | parts list |
| [hardware/wiring](hardware/wiring/README.md) | wiring pictures |
| [hardware/enclosure](hardware/enclosure/README.md) | the 3D files, print settings, and the script that makes them |
| [docs/BUILD.md](docs/BUILD.md) | building guide |
| [docs/FIRMWARE.md](docs/FIRMWARE.md) | program, settings, commands, Wi-Fi |
| [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | what to do if something does not work |

## Licence

[MIT](LICENSE). Use it, change it, build on it.
