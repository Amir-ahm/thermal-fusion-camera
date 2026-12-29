# Troubleshooting

Start with the simple things: loose plugs, a wire on the wrong pin, a battery that is empty or does not touch its contacts.

Before you touch a wire: on/off button off, USB out, battery out.

- [Screen](#screen)
- [Picture](#picture)
- [Words on the screen](#words-on-the-screen)
- [Temperatures](#temperatures)
- [Power](#power)
- [Computer, upload and Wi-Fi](#computer-upload-and-wi-fi)

## Screen

| What you see | Likely cause | What to do |
|---|---|---|
| Dark, nothing at all | No power | On USB: check VCC (5 V joint), GND and LED (3V3 joint). On the battery: see [Power](#power) |
| White | The screen has power, but one of its five signal wires is loose or on the wrong pin | Check CS 41, RESET 38, DC/RS 42, SDI 40, SCK 39. If they are right, set `TFT_SPI_HZ` to 20000000 |
| Stray dots | The signal is too fast for your wires | Set `TFT_SPI_HZ` to 20000000 |
| Warm things look blue, cold ones orange | Red and blue are swapped in this screen | Set `TFT_SWAP_RB` to 1 |
| Colours like a photo negative | This screen needs inverted colours | Set `TFT_INVERT` to 1 |
| Everything is upside down | The screen is built in the other way round | Set `TFT_ROTATION` to 3 |
| Mirrored and upside down | The camera is set for tests on the table | Send `set desk=0` |

The `TFT_` settings are in `config.h`, see [FIRMWARE.md](FIRMWARE.md#settings).

## Picture

| What you see | Likely cause | What to do |
|---|---|---|
| Nothing moves, yellow frame, HOLD | The picture is frozen | Press the trigger |
| A press on the trigger does nothing | A plug is loose, or pin 14 is connected to GND all the time | Check the wire from pin 14. Look whether the two solder joints of the trigger touch |
| HOLD ends by itself after 3 seconds, then a notice about Wi-Fi appears | The latching button is used as the trigger | Take the button that springs back |
| The heat lies beside the thing | The line-up does not fit, or the thing is very near | Do the [line-up](BUILD.md#16-line-up-heat-and-picture). Closer than half a metre a small offset is normal |
| Faint upright stripes in the dark | The camera chip's own pattern has not been measured | `stripes learn`, see [step 16](BUILD.md#16-line-up-heat-and-picture) |
| Thin horizontal lines on battery power, more while you move | The booster delivers its 5 V a little unevenly, and the camera chip shows it. On USB the lines are gone | You can only reduce them: Wi-Fi off, thick and short wires in the power line, good contacts. The program takes out most of the rest. In a quick movement some stay. In case they disturb you: [a capacitor at the booster](BUILD.md#18-in-case-you-need-it-a-capacitor-against-lines) |
| Light and dark bands under a lamp | The lamp flickers with the mains | Set `MAINS_HZ` to 50 or 60, whichever your country has |
| Only a round spot is bright in the dark | The night lights have a narrow beam. That is normal | Point the camera at what you want to see. A layer of matt sticky tape over the two small holes may spread the light; we have not tried it |
| The dark picture is noisy and slow to clear | There is hardly any light | Hold the camera still for a second or two |
| Unsharp | The lens of the night camera has been turned | It is a screw. Turn it a little until the picture is sharp |
| One picture is mirrored or on its head, the other is not | Camera or heat sensor is glued in another way round | Change `CAM_HMIRROR`, `CAM_VFLIP`, `THERMAL_FLIP_X` or `THERMAL_FLIP_Y` in `config.h` |
| Grey in FUSION, blue in THERMAL outside the four white corners | Heat is only measured between the corners | Normal. It does not mean cold. Turn the camera, or use SCAN |

## Words on the screen

A red frame round the picture means that something has failed or that the battery is nearly empty.

| Word | Meaning | What to do |
|---|---|---|
| `NO HEAT` | The heat sensor is silent | The camera restarts it by itself within seconds. If that does not help, take away all power (button off **and** USB out) for a moment. Then check its four wires. If it comes back often, set `I2C_HZ` to 400000 |
| `NO CAMERA` | The night camera is silent | The program tries to restart it every few seconds. If the word stays, check the ribbon: straight, fully in, lock closed |
| `NO SENSORS` | Both are silent | Check the 3V3 joint and the GND joint first |
| `NO LIGHTS` | The wire from pin 2 to the transistor is open or touches GND | Check pin 2, the 1 kilohm resistor and leg B. An LED without contact may go unnoticed, so look through a phone camera, too |
| `BAT?` | There is no voltage at pin 1 | Normal on USB with the on/off button off. On the battery: check the wire to pin 1 and the two resistors |
| Percentage in yellow | The voltage of the battery jumps | A loose contact. See [Power](#power) |
| `BATTERY EMPTY` | The voltage was too low for about 10 seconds, so the camera has stopped its work | Switch it off at the button, because the screen still uses power. Then charge |
| `WARMING UP` | The heat sensor has just been switched on | Wait. In the first minutes it reads up to 1 °C too low |
| `GO CLOSER`, SPOT in yellow | The thing in the cross is too small, or you point at an edge | Go closer. The number is a mixture of two things |
| `35% seen` (SCAN) | So much of the screen has been measured | Normal. Go on until the whole screen is filled |
| `SLOWER` (SCAN) | You move faster than the heat sensor can follow | Move more slowly |
| `LOST`, then `GO BACK` (SCAN) | The camera no longer knows where it looks | Nothing is deleted. Point it at something you have already scanned |
| `Thermal NOT FOUND` at the start | No answer from the heat sensor | Swap SDA and SCL, check the plugs. After an upload, one restart can help |
| `Camera NOT FOUND` at the start | No answer from the night camera | Check the ribbon, see [step 5](BUILD.md#5-night-camera) |
| `Restarted by itself: low voltage` | The voltage broke down for a moment | A weak contact or an empty battery. See [Power](#power) |
| `Restarted by itself: the heat sensor` | The heat sensor hung, and only a restart helped | Check its wires if it happens again |
| `Restarted by itself: a crash` | A fault in the program | Open an issue and add what `stat` answers |

Never connect the wires of the heat sensor to GND or 5 V to imitate a fault. That can overwrite its calibration for good.

## Temperatures

| What you see | Cause |
|---|---|
| Far things read too low | The measuring spot grows with the distance, about 6 cm at 1 m and 12 cm at 2 m, and mixes the thing with what is behind it. A face reads about 0.3 °C too low at 1 m, 1 °C at 2 m and 3 °C at 3 m |
| Shiny metal reads nonsense | It mirrors the heat of other things |
| A window hides everything behind it | Heat does not pass through glass |
| Everything is off by the same amount | The maker of the sensor allows 2 °C in the middle of the picture and 3 °C at its edges. You can [check and correct it](BUILD.md#17-check-the-temperature) |

## Power

**The camera stays dark on the battery, goes out when you move it, or the percentage is too low.** In nearly all cases voltage gets lost on the way. Measure while the camera runs, one point after the other. Black tip on minus, red tip on plus. Never let the tips touch each other.

This is what we measured with a battery of 3.96 V at rest:

| Where | Volts | Lost before it |
|---|---|---|
| Charger, OUT+ to OUT- | 3.65 | 0.3 V in the holder, its wires and the charger |
| Booster, VIN+ to VIN-, with thin jumper wires and three plugs in the line | 3.35 to 3.45 | 0.25 V more |
| The same with 22 AWG wire and plugs only at the on/off button | about 0.2 V higher than that | hardly anything |

| What you see | Likely cause | What to do |
|---|---|---|
| Dark, although the battery is full | A broken joint, often at the pads of the charger | With the battery out, test every connection for a beep while you move the wire |
| Goes out when shaken | The battery moves in its holder, or a plug is loose | Battery out first. Bend the contact out a little, or put a drop of solder on the plus contact of the empty holder so that it stands out. Never solder on the battery itself |
| 0 V at OUT+ and OUT-, but B+ and B- are right | The protection of the charger has switched off | Look for a short first: battery out, everything off the OUT pads, beep test. Then battery in and the charging cable in once |
| Charger dark | The cable is in the long opening, which leads to the main board | Charging is the small single opening |
| Charger blue at once, battery not full | The battery does not touch both contacts | Pull the cable, take the battery out, clean the contacts and bend them out a little |
| Charger blue with a weak red flicker | It finds no battery | The same |
| The percentage climbs while you charge with the camera on, and falls again soon after | Charging lifts the voltage, so the battery looks fuller than it is | Normal. Charge with the camera off |
| A full battery shows clearly less than 100 % | Your wires lose more than ours | Set `BAT_LOSS`, see [FIRMWARE.md](FIRMWARE.md#battery-level) |
| The booster gives far more than 5 V | It is not set yet, or its screw has moved | Button off at once, battery out, then unplug VOUT+ and VOUT-. Set it to 5.0 V with nothing connected, then glue the screw |
| Anything gets hot | A short | Button off, USB out, and the battery out if you can do that safely. Look for bare metal that touches |

## Computer, upload and Wi-Fi

| What you see | Likely cause | What to do |
|---|---|---|
| The upload stops with an error | The upload speed is too high | Set *Tools > Upload Speed* to 115200 |
| No port in the Arduino IDE | Wrong socket, or a cable that only charges | Use the socket marked UART and the cable that came with the board |
| The port can't be opened | Another program uses it | Close the Serial Monitor or the PC tool |
| Silent after an upload | The board did not restart cleanly | Pull the USB cable, wait a few seconds, plug it in again |
| No text in the Serial Monitor | Wrong speed | Set it to 115200 baud, then press RST on the board |
| `error: stripes -2` | Too bright | Point the camera away from lamps and windows, then `stripes learn` again |
| `WIFI IS NOT SET UP` | The camera does not know your network yet | [Wi-Fi set-up](FIRMWARE.md#wi-fi) over USB |
| `WIFI NOT FOUND` | Out of range, wrong password, or a 5 GHz network | Go closer to the router. Do the set-up again |
| `The camera does not answer`, right after you have plugged it in | On some computers opening the port restarts the board | Wait a few seconds, then send the command again |
| The PC tool finds no camera | Wi-Fi of the camera is off, or the computer is in another network | Hold the trigger for 3 seconds until `WIFI ON` appears |
| The camera does not accept the key | The set-up was done from another computer | Do the set-up once from this computer |
| A new program was not taken | It did not run well for a minute, or the battery is low | The old program is still there. Charge the battery, check the file, try again. Over USB you can always load a program |
