# Program

The program runs on the main board. You need the Arduino software once to load it. After that, small changes go over USB or Wi-Fi with a few commands.

- [Install](#install)
- [Settings](#settings)
- [Commands](#commands)
- [PC tool](#pc-tool)
- [Wi-Fi](#wi-fi)
- [New program without a cable](#new-program-without-a-cable)
- [Source files](#source-files)

## Install

These versions work together. Newer ones may work as well, but the camera part of the program is matched to this version of the ESP32 package, so start with these.

| What | Version |
|---|---|
| [Arduino IDE](https://www.arduino.cc/en/software) | 2 |
| Boards package **esp32** by Espressif Systems | 3.2.1 |
| Library **LovyanGFX** | 1.2.28 |
| Library **Adafruit MLX90640** | 1.1.2 |
| Library **Adafruit BusIO** | 1.17.4 |

1. Install the Arduino IDE.
2. Open the *Boards Manager*, look for `esp32` and install the package by Espressif Systems, version 3.2.1.
3. Open the *Library Manager* and install **LovyanGFX** and **Adafruit MLX90640**. When it asks about missing dependencies, choose *Install without dependencies*, then install **Adafruit BusIO** as well. The others are about 50 libraries that the camera doesn't need.
4. Open `firmware/ThermalFusionCam/ThermalFusionCam.ino` from this repository.
5. Set these values in the menu *Tools*:

   | Setting | Value |
   |---|---|
   | Board | ESP32S3 Dev Module |
   | PSRAM | OPI PSRAM |
   | Flash Size | 8MB |
   | Partition Scheme | 8M with spiffs (3MB APP/1.5MB SPIFFS) |
   | Upload Speed | 115200 |

6. Plug the USB cable into the main board's socket marked **UART** (in the finished camera the one nearer to the charging opening) and choose the new port in the menu *Tools*. In the finished camera, the on/off button must be **off** while this cable is in.
7. Press *Upload*. The first time takes several minutes, because everything is compiled.

The faster upload speeds fail on our board, so leave it at 115200. If the camera stays silent after an upload, unplug the cable for a moment and plug it in again.

## Settings

Everything you may want to change stands at the top of `firmware/ThermalFusionCam/config.h`, each with a short explanation. Change it, then upload again. The most useful ones:

| Setting | Standard | What it does |
|---|---|---|
| `TFT_ROTATION` | 1 | 1 = the screen's row of 14 pins is on the right. 3 = on the left. If the picture is upside down, use the other one |
| `TFT_SWAP_RB` | 0 | 1 = swap red and blue, if warm things look blue |
| `TFT_INVERT` | 0 | 1 = if the colours look like a photo negative |
| `TFT_SPI_HZ` | 40000000 | Speed of the wires to the screen. 20000000 if you see stray dots or a white screen |
| `I2C_HZ` | 800000 | Speed of the wires to the heat sensor. 400000 if its picture has faults |
| `MAINS_HZ` | 50 | 50 in the UK and Europe, 60 in North America. The wrong value gives bands in lamp light |
| `USE_FAHRENHEIT` | 0 | 1 = temperatures in °F |
| `WARM_FROM` | 1.5 | FUSION: how many degrees warmer than its surroundings a thing must be to glow |
| `BATTERY_SENSE` | 1 | 0 = the two resistors of the battery level are not fitted |

The line-up settings can also be changed while the camera runs, without an upload. The camera keeps them when it is switched off, until you send `defaults` or upload a program with other line-up numbers in `config.h`.

| Name | Range | Standard | What it does |
|---|---|---|---|
| `zoom` | 1 to 3 | 1.6 | 1 = the whole 160° lens, 3 = the closest. The same in all modes |
| `heatx` | -15 to 15 | -5.2 | Where the heat sensor looks, in degrees to the right of the camera |
| `heaty` | -15 to 15 | 1.5 | The same, downwards |
| `heatw`, `heath` | 45 to 65, 28 to 42 | 55, 35 | What the heat sensor sees, in degrees. Leave it |
| `level` | -6 to 6 | 0 | Turns the picture clockwise, in degrees, if upright things lean |
| `desk` | 0 or 1 | 0 | 1 = tests on the table with the lens towards you: mirrored, screen turned |

How to find your own values is in the [building guide](BUILD.md#16-line-up-heat-and-picture). After every change of `zoom`, `heatx`, `level` or `desk` send `stripes learn` once.

### Battery level

The percentage is worked out from the voltage at the booster. On the way from the battery some of it gets lost, and how much depends on your wires and contacts. Two settings correct that. Do them in this order, and upload the program after the first one:

- `BAT_TRUE` (1.03) makes the camera's reading agree with your meter. Let the camera run on its battery with Wi-Fi on. Measure between VIN+ and VIN- of the booster, then send `get` and read `bat=`, both in volts. New value = old value x meter / `bat`.
- `BAT_LOSS` (390) is the voltage that gets lost, in millivolts. Charge the battery fully and measure it with the camera off. Switch the camera on and read `bat=` after a minute. The difference is your value. If a full battery shows too little, the value is too small.

It is an estimate from a voltage. Expect it to be right within about 5 %.

## Commands

The camera listens on USB at 115200 baud. Type a command into the Serial Monitor of the Arduino IDE and press Enter, or use the PC tool below. Except for `view`, the answers begin with `ok` or `error`.

| Command | What it does |
|---|---|
| `get` | Shows mode, battery and line-up settings |
| `set zoom=2 heatx=-4.5` | Changes one or more line-up settings and keeps them |
| `defaults` | Back to the line-up settings in `config.h` |
| `mode fusion` | Changes the mode: `fusion`, `thermal`, `scan` or `night` |
| `hold` | Freezes the picture, or lets it run again |
| `view` | Sends the picture that is on the screen (for the PC tool) |
| `stat` | Health report: running time, restarts and their causes, age of the pictures, warnings |
| `heat` | Temperatures in the middle of the picture |
| `heat zero=1.2` | The camera reads 1.2 degrees too warm at 25 °C: takes that off. -5 to 5, 0 = no correction. How to find the number is in the [building guide](BUILD.md#17-check-the-temperature) |
| `stripes learn` | Measures the faint upright stripes of the camera chip. 2 seconds, not towards a lamp. A new camera needs this once |
| `stripes forget` | Forgets that measurement |
| `batcheck` | Tests the wire from the battery level to pin 1 |
| `baud 921600` | Faster USB, until 3 seconds after the last command |
| `wifi` | Shows the state of Wi-Fi. `wifi on` and `wifi off` switch it. `wifi set` is used by the PC tool |
| `update` | Takes a new program over Wi-Fi (for the PC tool) |

## PC tool

`tools/thermalcam.py` sends these commands for you and saves pictures. It needs [Python](https://www.python.org/) 3.9 or newer and three packages:

```
pip install pyserial pillow numpy
```

Replace `COM3` with the port that the Arduino IDE shows. On Linux and macOS it looks like `/dev/ttyACM0` or `/dev/cu.usbmodem1101`. Close the Serial Monitor first, because only one program can use the port.

```
cd tools
python thermalcam.py --port COM3 stat
python thermalcam.py --port COM3 view
python thermalcam.py --port COM3 set zoom=2
```

`view` saves the picture as it is on the screen, without the numbers beside it, as a PNG file in the folder you are in. All other commands from the table work the same way, except `baud`: the tool sets the speed by itself. `python thermalcam.py --help` lists them.

## Wi-Fi

With Wi-Fi the same commands work without a cable, also while the camera runs on its battery. It is off by default, because the radio makes lines in the picture on battery power.

**Set it up once, over USB, with the on/off button off:**

```
python thermalcam.py --port COM3 wifi-setup
```

The tool asks for the name and the password of your home network. It must be a 2.4 GHz network. The tool also makes a secret key and stores it in the camera and in your home folder (`.thermalcam_key`). Only a computer with this key can talk to the camera. The name and the password are stored only in the camera.

Right after the set-up Wi-Fi is already on, so you can go on with point 2.

**Use it:**

1. Hold the trigger for 3 seconds until the screen says `WIFI ON`. The words disappear after 3 seconds, and nothing else on the screen shows that Wi-Fi is on.
2. On the computer: `python thermalcam.py --port wifi view`, or any other command with `--port wifi`.
3. Hold the trigger for 3 seconds again until it says `WIFI OFF`. If you forget it, Wi-Fi switches itself off 10 minutes after the last command.

| The screen says | Meaning |
|---|---|
| `WIFI NOT FOUND` | Your network was not found within 30 seconds: out of range, a changed password, or a 5 GHz network |
| `WIFI IS NOT SET UP` | Do the set-up over USB first |

## New program without a cable

1. Compile it in the Arduino IDE: *Sketch > Export Compiled Binary*. The file `ThermalFusionCam.ino.bin` then lies in a subfolder of `build` inside the sketch folder. Take exactly this one, not the files with `merged`, `bootloader` or `partitions` in their name.
2. Switch Wi-Fi on with the trigger.
3. `python thermalcam.py --port wifi update <path to ThermalFusionCam.ino.bin>`

The camera checks the file with your key, stores it beside the old program and starts it on trial. If every sensor that worked before works for a minute, and the tool can connect again, it stays. If not, the camera goes back to the old program by itself after three minutes. The tool waits and tells you the result. Leave the picture running meanwhile: time in HOLD does not count as working. With a low battery the camera refuses an update.

A program that hangs, for example because of a wrong setting for PSRAM, can't go back by itself. Switch the camera off and on, then the old program starts. The same happens if you switch the camera off before the tool says that the new program stays.

The first program must go in over USB, because the memory layout has to be the one from the table above.

## Source files

All files lie in `firmware/ThermalFusionCam`. They are included in this order, and each one begins with a few lines on what it does and how it works.

| File | What it does |
|---|---|
| `ThermalFusionCam.ino` | includes all others; start and main loop |
| `BatteryGauge.h` | battery voltage to percentage, low battery warning and stop |
| `config.h` | pins and settings |
| `display.h` | the screen's driver and its connection |
| `common.h` | layout, types and state that several files share, line-up settings |
| `heat_sensor.h` | reads the heat sensor, removes noise, finds SPOT, MIN and MAX (task "thermal") |
| `camera_chip.h` | sets the camera chip: part of the lens, exposure, amplification, column lines |
| `row_lines.h` | finds the lines that the camera chip leaves in columns and rows; brightness curve |
| `motion.h` | follows the camera's movement, so that pictures can be averaged in the hand |
| `camera.h` | light meter, noise removal, exposure control (task "camera") |
| `palette.h` | colour tables and the dot pattern that hides the screen's colour steps |
| `level.h` | turns the picture level |
| `fusion.h` | brings heat and camera together |
| `scan.h` | SCAN: a map of the measured heat all round the camera |
| `quiet_areas.h` | removes noise within one picture where nothing can be averaged over time |
| `prepare.h` | the work that is done once for each picture before it is drawn |
| `drawing.h` | draws the picture row by row and sends it to the screen; short notices |
| `sidebar.h` | numbers, warnings and battery beside the picture; check of the night lights |
| `controls.h` | modes and trigger |
| `reports.h` | answers to "heat", "stat" and "view"; changes of the line-up settings |
| `wireless.h` | Wi-Fi: connection to a PC, new programs over the network |
| `commands.h` | reads and runs the commands |
