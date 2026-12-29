# Case

Five printed parts and eight M3 screws. All files are already turned the way they are printed. No supports.

![The five printed parts with their names and files](../../docs/images/printed_parts.jpg)

**[Download all 3D files in one ZIP](https://github.com/Amir-ahm/thermal-fusion-camera/raw/main/hardware/enclosure/thermal-fusion-camera-3d-files.zip)**: the `.stl` files for the 3D printer, the `.step` files for CAD programs and the print settings. Or click on a single file below and download it with the arrow at the top right.

| File | Part | How it lies on the bed | Our colour |
|---|---|---|---|
| [head.stl](head.stl) | Head: holds everything | front rim down | white |
| [front_plate.stl](front_plate.stl) | Front plate with the window for the sensors | outside face down | white |
| [front_plate_label.stl](front_plate_label.stl) | The name on the front plate, a second colour | together with the front plate | light blue |
| [back.stl](back.stl) | Back cover: holds the screen | screen side down | white |
| [sensor_bar.stl](sensor_bar.stl) | Sensor bar: holds the night camera, the heat sensor and the two LEDs | sensor face down | white |
| [grip.stl](grip.stl) | Grip with the hole for the trigger | standing on its base | light blue |

The `.step` files are the same parts for CAD programs. Assembled, the camera is 129 mm wide, 176 mm tall and 115 mm deep.

## Print settings

We used PLA, a 0.4 mm nozzle, 0.2 mm layers and a textured plate at 65 °C, on a printer with a moving bed (Bambu Lab A1).

| Part | Walls | Infill | Brim | Filament | Time |
|---|---|---|---|---|---|
| Sensor bar | 3 | 15 % | none | 8 g | 0.5 h |
| Head, front plate, back cover, together | 3 | 15 % | 6 mm on the head | 104 g | 4 h |
| Grip | 4 | 20 % | 10 mm, outside only | 56 g | 4.5 h in the slowest mode, 2.3 h at normal speed |

- **The brims matter.** The head stands on a thin rim and can come loose in the first layers. The grip is tall and leans: with a small brim at normal speed it can fall over near the end. A 10 mm brim and the slowest mode hold it safely.
- **The grip leans to the side**, along X. If your printer moves its bed in the other direction, turn the grip by 90 degrees, so that the bed does not rock it.
- **The name:** load `front_plate.stl` and `front_plate_label.stl` together as one object with two parts and give the letters their own colour. The letters are 0.6 mm deep and lie flush in the face. If you print with one colour only, leave the second file out. Then the name is cut into the plate.
- **Check your slicer.** It must not add supports.

PLA becomes soft at about 55 °C. Don't leave the camera in a hot car.

## Screws

Eight M3 x 12 with a socket head: four from the front through the front plate, four from the back through the back cover. For the front plate 10 mm also works. They cut their own thread into holes of 2.6 mm. Stop when they are snug. The holes have a diameter of 3.4 mm where the screw only passes through.

The two small blind holes at the ends of the sensor bar are not used.

## Changing the case

`build_enclosure.py` builds all parts with [FreeCAD](https://www.freecad.org/) 1.1. All sizes stand at the top of the file, with a word on what they are for.

```
freecadcmd build_enclosure.py
```

It takes about a minute. It writes `.stl` and `.step` files and `enclosure.FCStd`, the whole case as a FreeCAD file, next to the script, and replaces those of the last run. Then it prints the size of every part and how much the parts overlap. Every overlap must be 0.0.

In `enclosure.FCStd` the back cover has its wide edge on the left. We put it on turned by 180 degrees, together with the screen, so in the [building guide](../../docs/BUILD.md#14-put-everything-into-the-case) the wide edge and the screen's row of pins are on the right. Both ways fit.

Measure your boards before you print. These are the sizes the case is made for:

| Part | Size in mm | Name in the script |
|---|---|---|
| Screen, board | 108.0 x 61.7, holes 102.0 x 54.9 apart | `PCB_L`, `PCB_W`, `HOLE_DX`, `HOLE_DY` |
| Screen, glass above the board | 3.0 without touch, 4.05 with touch | `LCD_STACK` |
| Night camera, front of the lens | 10.0 wide, 7.7 above its block | `CAM_LENS_D`, `CAM_COLLAR_H` |
| Heat sensor, metal can | 9.2 wide, 12.0 above its board | `MLX_D` (0.4 larger), `MLX_COLLAR_H` |
| Charger with its USB-C socket | 25.1 x 16.9, board 0.7 thick | `TP_L`, `TP_W`, `TP_PCB_T` |
| Booster | 36.7 x 17.1 x 6.1 | `BOOST_PAD` |
| Main board with antenna | 57.0 x 27.8 | sets the size of the head: `PCB_GAP`, `BROW` |
| Buttons | 12 mm thread | `BTN_D` (12.2) |
| Battery holder with battery | 75.6 x 20.7 x 19.8 | lies free in the head |

For another name on the front, or none, change `LABEL`. The letters need a font file. Outside Windows, set `FONT_DIR` to the folder with your fonts and `FONTS` to the name of one of them.
