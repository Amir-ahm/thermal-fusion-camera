# Building guide

The order is: first everything works on the table, then it goes into the case. Do one step at a time and test it before you go on. When something does not work, you then know where to look.

You need the parts from the [parts list](../hardware/BOM.md) and the drawings in [hardware/wiring](../hardware/wiring/README.md). Some experience with a soldering iron helps. If this is your first time, practise on a few spare wires.

| Steps | What happens |
|---|---|
| [1](#1-load-the-program) to [7](#7-night-lights) | Program, screen, sensors, trigger and night lights, all on USB power |
| [8](#8-battery-holder-and-charger) to [11](#11-battery-level) | Battery power |
| [12](#12-print-the-case) to [14](#14-put-everything-into-the-case) | Case |
| [15](#15-first-charge) to [17](#17-check-the-temperature) | First charge, line-up, temperature check |
| [18](#18-in-case-you-need-it-a-capacitor-against-lines) | In case you need it: a capacitor against lines in the picture |

## Rules that protect you and the parts

- **Set the booster to 5.0 V before you connect anything to it** (step 9). It may arrive set much higher. Ours gave 16.1 V, which destroys the main board and the screen.
- **Take the battery out before you solder or change a wire.** Unplug USB as well.
- **Mind + and - of the battery.** The charger is not protected against a battery that is put in the wrong way round.
- **The heat sensor gets 3.3 V only.** Its red wire goes to the 3V3 joint, never to 5 V.
- **Never plug USB into the main board while the on/off button is on.** Otherwise the computer and the booster both feed the same 5 V line.
- **Charge with the camera switched off, and stay near it.** Never below 0 °C, and never with the charging cable and the computer cable in at the same time.
- Stop at once if anything gets hot, smells or swells. Take the battery out if you can do so safely.

A few words used below: a *pin* is the metal stick at the end of a wire or on a board, a *socket* is the black sleeve that is pushed onto it. *Left* and *right* are meant as you see them when you hold the camera and look at the screen.

**Using the meter.** Black lead into the socket marked COM, red lead into the one marked V, never into the one marked 10A. For volts, turn the knob to DC volts, range 20. To test a connection, turn it to the beep symbol: a steady beep means that the two points are connected. Never use a range marked A here, and never let the two tips touch each other or bridge two pads: on a battery both are a short circuit.

---

## 1. Load the program

Do this first, with no wires on the main board and no memory card in it. Then you know that the board, the cable and the computer work. If the camera that came with the board is not in its socket yet, put it in before you plug in USB: [step 5](#5-night-camera) shows how the socket works.

1. Set up the Arduino software as described in [FIRMWARE.md](FIRMWARE.md#install).
2. Plug the USB cable into the main board's socket marked **UART** and load the program.
3. Open the Serial Monitor at 115200 baud and press the small button marked RST on the board.

**You should see** some start-up text of the board itself. The last line must be `camera: ok, thermal: FAIL`. The board still has the camera it came with, and there is no heat sensor yet, so this is right.

**If not:** unplug the cable, wait a few seconds, plug it in again. If the upload itself fails, set the upload speed to 115200.

**If it says `camera: FAIL`:** some boards come with a camera that has another chip, and the program only knows the OV2640. Your night camera has the right one. Put it in now ([step 5](#5-night-camera)) and use it for all tests.

## 2. The shared joints

![Shared joints](../hardware/wiring/03_shared_joints.png)

The main board has only one pin for 3.3 V, one for 5 V and one for ground (GND) that you use here, but several parts need them. So you make three joints. Each one is a bundle of short wires that are soldered together at one end.

| Joint | Ends | Where they go |
|---|---|---|
| **3V3** | 3 | main board 3V3, screen LED, heat sensor VCC |
| **5 V** | 4 | main board 5V, screen VCC, night lights, booster VOUT+ |
| **GND** | 7 | main board GND, screen GND, heat sensor GND, trigger, night lights, booster VOUT-, battery level |

1. Cut jumper wires in half and strip the cut ends. Every end in the table gets a socket, except the two for the heat sensor: they get a pin, because the sensor's own cable ends in sockets.
2. Slide a piece of heat-shrink tube over the wires. Twist the bare ends together, solder them, pull the tube over the joint and shrink it.
3. Write a name on each joint.

**Check with the meter:** within one joint every end beeps with every other end. Between two joints there is no beep. To reach the metal in a socket, touch it through the small window in its side, or push a spare pin into it.

Ends that are not used yet must be sockets, because their metal is hidden inside the plastic. The two pins for the heat sensor are bare until step 4: after the check, put a piece of tape round each of them.

## 3. Screen

![Screen](../hardware/wiring/04_screen.png)

USB out first. Push one socket of each joint onto its pin on the main board: 3V3, 5V and GND. Look twice, because a plus joint on the GND pin is a short circuit. Then connect the screen:

| Screen | goes to |
|---|---|
| VCC | 5 V joint |
| GND | GND joint |
| LED | 3V3 joint |
| CS | pin 41 |
| RESET | pin 38 |
| DC/RS | pin 42 |
| SDI (MOSI) | pin 40 |
| SCK | pin 39 |

SDO (MISO) and all pins that begin with T_ stay free. Go by the names printed beside the pins, not by their position.

**You should see**, after plugging in USB: the words "Thermal Fusion Cam", then a camera picture. Without the heat sensor there is only the mode NIGHT.

**These warnings are normal until the missing part is connected:**

| It says | until |
|---|---|
| `NO HEAT`, with a red frame round the picture | step 4 |
| `NO LIGHTS`, with a red frame, once `NO HEAT` is gone, about half a minute after the start | step 7 |
| `BAT?` at the bottom right | step 11 |

**If the screen stays dark:** unplug at once and check VCC, GND and LED. **White:** one of the five signal wires is loose or on the wrong pin.

## 4. Heat sensor

![Heat sensor](../hardware/wiring/05_heat_sensor.png)

USB out first. The names are printed beside the sensor's white plug. Go by them, not by the colours of the cable.

| Heat sensor | goes to |
|---|---|
| VCC | **3V3 joint** |
| GND | GND joint |
| SDA | pin 21 |
| SCL | pin 47 |

**You should see** "Thermal OK" on the start screen, then a picture with heat colours. Hold your hand in front of the sensor: it shows up warm. The colours do not fit the camera picture yet. That is normal as long as both parts lie loose on the table.

**If it says "Thermal NOT FOUND":** SDA and SCL are swapped, or a plug is loose. Swapping them does no harm.

Never connect the sensor's signal wires to GND or 5 V "to test something". That can damage its calibration memory for good.

## 5. Night camera

![Night camera](../hardware/wiring/06_night_camera.png)

The night camera replaces the camera that came with the main board. It uses the same socket. USB out first.

![The camera socket and its lock](images/camera_socket.jpg)

1. The black bar in the white socket is the lock. Pull it about 1 mm towards the camera. It stays on the socket.
2. Slide the ribbon out and look which side its gold contacts are on: they face the board. Never pull it while the lock is closed.
3. Slide the ribbon of the night camera in, straight and with its contacts on the same side. Push the black bar back.
4. Let the camera lie on the metal cover of the main board, as the old one did. It will sit there in the finished camera, too.

**You should see** "Camera OK" at the start, then a sharp picture in the mode FUSION, grey with heat colours in the middle. It may stand on its head while the parts lie on the table. It is upright when the main board hangs down with its USB sockets at the bottom, as in the finished camera.

**If it says "Camera NOT FOUND":** the ribbon sits crooked or not deep enough, or it is the wrong way up. Unplug USB, open the lock and try again.

## 6. Trigger

![Trigger](../hardware/wiring/07_trigger_button.png)

USB out first. This is the **momentary** button: it springs back. Solder a wire with a socket to one of its two wires and a wire with a pin to the other. It does not matter which is which. Cover both joints with heat-shrink tube.

- The socket goes onto pin 14. Look twice: the next pin is 5V, and a press would short the 5 volts.
- The pin goes into a free socket of the GND joint.

**Check with the meter before you plug it in:** beep while you press, silence when you let go.

**You should see:** a short press changes the mode. Held for about half a second, the picture stands still, HOLD appears and the frame turns yellow. The next press lets it run again.

**If a press does nothing:** a plug is loose, or pin 14 is connected to GND all the time because the two solder joints touch. **If HOLD ends by itself after 3 seconds and a notice about Wi-Fi appears:** you have the latching button in your hand.

## 7. Night lights

![Night lights](../hardware/wiring/08_night_lights.png)

USB out first. Two infrared LEDs in a row. The main board switches them through a transistor, because a pin of the board can't deliver enough current. The 100 ohm resistor keeps the current at about 20 mA. Never leave it out.

**Which resistor?** Our LEDs may carry 30 mA, so 100 ohm is right for them. If yours are made for 20 mA, like the ones linked in the [parts list](../hardware/BOM.md#small-parts), take 150 ohm instead. The light is then a little weaker.

**First find the legs of your transistor.** Hold it with the flat face towards you and the legs down. Ours are E, B, C from left to right, but other makers sell the same type with E and C swapped.

![Testing the legs of the transistor](images/transistor_test.png)

1. Turn the meter to the diode symbol. Red tip on the middle leg, black tip on one outer leg, then on the other. Both times you should read about 0.55 to 0.75 V (many meters show 550 to 750). Then the middle leg is B.
2. Twist one end of a 100 kilohm resistor round the middle leg. Press its free end together with the red tip onto one outer leg, and put the black tip on the other outer leg. Then the same the other way round.
3. One way gives a number of about 900 to 1200. The other way the meter shows `1` or `OL`, which means nothing gets through. Where you get the number, the leg under the **red** tip is C and the one under the black tip is E.

**Then solder the chain:**

| From | To |
|---|---|
| free socket of the 5 V joint | LED 1, long leg (+) |
| LED 1, short leg | LED 2, long leg (+) |
| LED 2, short leg | 100 ohm resistor (or 150, see above), then leg C |
| main board pin 2 (between 1 and 42) | 1 kilohm resistor, then leg B |
| leg E | free socket of the GND joint |

The two wires to the 5 V joint and to the GND joint end in a pin, the wire to pin 2 ends in a socket. Cut these ends from jumper wires. Put the 1 kilohm resistor close to that socket: it protects pin 2 only from what happens behind it. The LEDs end up 70 mm apart in the sensor bar, so make the wire between them long enough. Cover every solder joint with heat-shrink tube, or insulate it with hot glue. No bare legs may touch.

**You should see** almost nothing with your own eyes, at most a faint red. Don't look into the LEDs from close by. Look at them through the front camera of a phone: both glow faintly purple, in all modes.

**If both are dark:** one LED is the wrong way round, or a joint is open. They hang in one chain, so one fault darkens both. **If the camera says NO LIGHTS**, look at the wire from pin 2 to leg B first. **If something gets warm or the screen goes out:** there is a short. Pull the USB cable.

---

## 8. Battery holder and charger

![Battery and charger](../hardware/wiring/01_battery_and_charger.png)

Hold the charger with the USB-C socket down and the parts facing you. The pads at the top are then, from left to right: **OUT+, B+, B-, OUT-**. Compare with the names printed on your board. The two pads beside the USB-C socket stay empty.

1. Battery out of the holder. Solder the red wire of the holder to B+ and the black one to B-. Take care that no solder joins B- and OUT-: the protection of the battery sits between them.
2. The battery is still out. Beep test between B+ and B-: a short chirp is fine, a steady beep is a short. Find it before you go on.
3. Measure the battery alone, before it goes into the holder: red tip on the end marked +, black tip on the end marked -. It must show 3.0 to 4.2 V without a minus sign.
4. Put the battery in. The end marked - goes to the spring. Both ends are flat, so compare the marks on the battery with those in the holder.
5. Measure at B+ and B-, then at OUT+ and OUT-. Both should show the voltage of the battery again, without a minus sign.

**If OUT shows 0 V but B+ and B- are right:** make sure first that nothing bridges OUT+ and OUT-. Then: some of these chargers wake up only after they have had USB power once. Plug a charging cable in, pull it out and measure again.

**If B+ and B- show 0 V:** the battery does not touch both contacts. Press it fully in. If that does not help, take it out and bend the contact out a little.

**Do the first full charge now, on the table.** Put the charger and the battery on something that can't burn, plug a USB-C cable into the charger and stay near. Red means charging, steady blue means finished. This takes several hours. The charger gets warm. If anything gets too hot to touch, smells or swells, pull the cable. A blue light with a battery that is not full means bad contact in the holder. When it is finished, pull the cable out.

## 9. Set the booster to 5.0 V

![On/off button and booster](../hardware/wiring/02_power_button_and_booster.png)

Charging cable out, battery out. From here on, use the thick 22 AWG wire for the whole power line. About 15 cm for each piece is enough: in the case the charger sits on the left and the booster on the right. Thin jumper wires lost a quarter of a volt in our camera, and that shortens the time until it switches off.

1. Solder a thick red wire to **OUT+** of the charger and one to **VIN+** of the booster. Solder a socket to the free end of each: cut a jumper wire in half and use the end with the socket.
2. Solder a pin, from a jumper wire as well, to each of the two wires of the on/off button. This is the **latching** button. It has no + or -: both its wires belong to the red line, one goes to OUT+, the other to VIN+. The plugs let you take it off again when it goes through the wall of the case. Cover the four soldered joints of points 1 and 2 with heat-shrink tube. Push the tube onto the wire before you solder. The wire at OUT+ is live as soon as the battery is in, even with the button off.
3. Solder a thick black wire from **OUT-** straight to **VIN-**.
4. Push the two pins of the button all the way into the two sockets, so that no metal shows.
5. Battery in, button on. Measure at VIN+ and VIN-: the voltage of the battery. Button off: 0 V.

Now the important part. **Nothing is connected to VOUT+ and VOUT- yet.**

Keep metal tools away from the two boards while the battery is in, except the small screwdriver on the brass screw.

6. Button on. Measure at VOUT+ and VOUT-. If the meter shows only `1` or `OL`, it is more than 20 V: turn the knob to the next higher DC range.
7. Turn the small brass screw at the end of the blue block five full turns, then measure again. Go on in the direction in which the number moves towards 5.0. It can take 10 to 20 turns in all.
8. Stop at **5.0 V**.

![The screw of the booster](images/booster_screw.jpg)

9. Button off, battery out. Put a drop of hot glue on the screw and let it cool. Then battery in, button on, and measure once more: still 5.0 V. If the screw moves later, the voltage can climb and destroy the screen and the main board.

## 10. Run it from the battery

1. Button off, battery out. Solder a thick red wire to **VOUT+** and a black one to **VOUT-**, each with a pin at its free end. Heat-shrink tube over the joints between wire and pin. From now on the two pins must never touch each other while the button is on.
2. Battery in, button on. Measure between the two pins: +5.0 V, with the red tip on the red wire. Button off, battery out again.
3. **USB out of the main board.** Red pin into the 5 V joint, black pin into the GND joint.
4. Battery in, button on.

**You should see** the same picture as on USB. Measured at the 5 V joint while the camera runs (through the small window in the side of a plug), 4.75 V or more is fine. Ours has 4.9 V.

**If it stays dark or goes out when you move the wires:** a joint or a contact in the holder is weak. Measure from the battery onwards, point by point, until you find where the voltage gets lost. [Troubleshooting](TROUBLESHOOTING.md#power) has the numbers of our camera to compare with.

## 11. Battery level

![Battery level](../hardware/wiring/09_battery_level.png)

Button off, battery out, USB out. Two resistors of 100 kilohm halve the voltage of the battery, so that pin 1 of the main board can measure it.

**VIN+ of the booster > 100 kilohm > pin 1 > 100 kilohm > GND joint**

Solder the upper wire to VIN+ of the booster, after the on/off button, not to the battery itself. Then the resistors use nothing while the camera is off. The wire from the middle ends in a socket for pin 1, the lower one in a pin for the GND joint. Only the middle of the two resistors goes to pin 1. The battery or 5 V straight on pin 1 can destroy it. Insulate all three joints, each on its own. Then battery in, button on.

**You should see** a percentage at the bottom right of the screen. For the first 8 seconds it shows `--%`.

**If it says `BAT?`:** there is no voltage at pin 1. On USB power with the on/off button off that is normal.

**Set the percentage for your build now,** while you can still reach VIN+ and VIN- of the booster with the meter. [FIRMWARE.md](FIRMWARE.md#battery-level) says how. You need the [PC tool](FIRMWARE.md#pc-tool) and Wi-Fi for it:

1. Button off. USB cable into the main board, then do the [Wi-Fi set-up](FIRMWARE.md#wi-fi). Pull the cable out again.
2. Button on. Hold the trigger for 3 seconds until the screen says `WIFI ON`.

---

## 12. Print the case

Five parts, no supports, PLA. Files, settings and the way each part lies on the bed are in [hardware/enclosure](../hardware/enclosure/README.md). In short:

| Part | Walls | Infill | Brim | Took us |
|---|---|---|---|---|
| Sensor bar | 3 | 15 % | none | half an hour |
| Head, front plate, back cover on one plate | 3 | 15 % | 6 mm on the head | 4 hours |
| Grip | 4 | 20 % | 10 mm, outside only, slow speed | 4.5 hours |

Before you go on, try all parts without glue, with the battery and every USB cable out. If your boards have other sizes than ours, change the numbers at the top of `build_enclosure.py` and print again.

## 13. The sensor unit

The sensor bar holds the night camera, the heat sensor and the two LEDs. The main board is glued to the back of the camera. The case is built round this block, so take your time here. **Battery out, USB out.**

![The sensor bar from behind](images/sensor_bar.jpg)

1. Lay the bar on the table with its face down and the rings up. Turn it so that the short, wide ring is on the right and the tall ring on the left, as in the picture. The edge nearer to you is then the lower one.
2. **Night camera** into the short, wide ring. Let the lens touch the table. The ribbon points to the lower long edge. Push on the black block, never on the lens: the lens is a screw, and turning it changes the focus.
3. **Heat sensor** into the tall ring. Let the metal can touch the table. Its white plug points away from the camera. Turn the board until its edges run along the edges of the bar.
4. **LEDs** into the two small rings, from behind.
5. Hot glue (the orange dots in the picture): two small dabs each where the camera and the heat sensor meet their rings, one round the back of each LED. No glue on the lens, on the front of the metal can, on the ribbon or on the plug.
6. **Main board:** the ribbon is in its socket and the lock is closed. Lay the metal cover of the main board onto the back of the camera block, with the USB sockets towards the lower edge. Hold it square to the bar and check the three distances below. Then fix it with hot glue between the block and the metal cover, about 1 mm thick.

| Distance | Ours |
|---|---|
| the antenna end sticks out above the upper edge of the bar | 3 to 4 mm |
| the USB end sticks out below the lower edge | 28 mm |
| from the end of the bar on the camera's side to the nearest edge of the board | 24 mm |

![The finished sensor unit](images/sensor_unit.jpg)

Push all plugs on again while the battery and USB are still out. Then test everything once more on USB, with the on/off button off, before it goes into the case.

## 14. Put everything into the case

![All parts](images/parts.jpg)

**Battery out. USB out.** The wires on the main board stay on it. But pull these plugs, or the parts can't go in one after the other: all eight on the screen, those of the on/off button and of the trigger, the booster's two at the joints, and those of the battery level at pin 1 and at the GND joint. Write the name of its pin on a strip of tape round each plug first. Later the names on the main board are hidden.

1. **Sensor unit into the front plate.**

   ![Sensor unit in the front plate](images/front_plate.jpg)

   Lay the plate on its face. Put the bar in with the lenses towards the window. Its lower edge rests on the ledge, its ends fit between the two stops. The main board hangs down behind the name, with its USB sockets at the lower edge of the plate. Glue the two long edges of the bar to the plate. No glue at the short ends: the posts of the screen pass there with less than 1 mm of room.

   The small rib on the inside of the plate stands just above the charger. If your thick wires need the room, break it off with pliers.

2. **Trigger into the grip.** From outside into the round hole at the back of the neck, the nut from inside. Its two wires come out at the top.

3. **Grip onto the head.**

   ![The grip slides in from the back](images/grip.jpg)

   Slide the grip into the slot under the head, from the back. Feed the wires of the trigger up into the head and don't pinch them. No glue: the back cover locks the grip.

4. **Button, charger, booster into the head.**

   ![Inside view](images/inside.jpg)

   - On/off button from outside into the hole in the top, nut from inside.
   - Charger upright on its pad in the left front corner, with its USB-C socket down into the small hole. Foam tape behind it, hot glue at the sides. Try a charging cable now, with nothing at its other end: it must go all the way in. Then pull it out again.
   - Booster flat on its pad on the right, with the blue block up, on foam tape.
   - Look for a clear gap between VIN+ and VIN-. Then cover the solder joints of the booster with hot glue. Do the same with the two resistors of the battery level.

5. **Front plate onto the head.** Guide the main board into the head from the front. The two USB sockets end above the long hole in the floor. Four M3 x 12 screws through the corners. They cut their own thread, so stop when they are snug.

6. **Plug everything together:** the two plugs of the on/off button; the trigger to pin 14 and the GND joint (seen from the screen's side, USB sockets down, pin 14 is the second from below on the right); the booster's red wire into the 5 V joint and its black wire into the GND joint; the battery level to pin 1 (third from above on the left) and the GND joint; the eight wires of the screen as in [step 3](#3-screen). The screen stays outside for now. Pull gently at every plug. Lay the three joints and the wires into the free space at the sides, so that nothing presses against the back of the screen.

7. **Battery holder** across the floor behind the main board, open side up. Fix it with hot glue at its two ends, on the floor of the head and not on the grip.

8. **Test before you close it.** Battery in, screen still outside, button on. Try all four modes, the trigger and the night lights. **Then button off and battery out again:** as long as the battery is in, some plugs are live.

9. **Secure the plugs.** A dab of hot glue on every plug on the main board, on the screen and at the three joints. Tape or heat-shrink tube over the two plugs of the on/off button. When the glue is hard, put the battery back in, the right way round.

10. **First charge in the case,** while the screen still lies outside and you can touch the charger. Do [step 15](#15-first-charge) now, then come back here. Button off, cable out.

11. **Screen and back cover.** Lay the screen onto the four posts, with its row of 14 pins on the **right**. The back cover goes on top. Its wide edge is on the right, too. Four M3 x 12 screws.

**If the picture is upside down:** the screen lies the other way round. Turn it together with the back cover, or set `TFT_ROTATION` to 3 (see [FIRMWARE.md](FIRMWARE.md#settings)).

## 15. First charge

![The two openings in the floor](images/usb_holes.jpg)

There are two openings in the floor of the head:

- the **small single one** in the left front corner is for **charging**,
- the **long one** in the middle leads to the two sockets of the main board and is for the **computer**, only with the on/off button off. Use the socket nearer to the charging opening. That is the one marked UART.

Write "CHARGE" beside the small one and put a piece of tape over the long one. A charging cable in the wrong hole does not charge the battery.

**The first time you charge it in the case, the screen and the back cover are not on yet,** and the battery should be half full at most. After step 8 it is fuller than that: leave the camera on until the screen shows 50 % or less. A nearly full battery hardly warms the charger, so the test would tell you nothing. Switch the camera off, plug the cable into the small opening and stay near it. Touch the charger after 5, 10 and 15 minutes. It may get warm, not hot: the case is made of PLA, which becomes soft at about 55 °C. If all is well, you can charge with the case closed from then on.

Red means charging, steady blue means finished. Never charge below 0 °C, and never have both cables in at once.

After a full charge, switch the camera on without a cable. It should show close to 100 %. The number moves slowly on purpose, so give it a few minutes. If it still shows clearly less, set `BAT_LOSS` as described in [FIRMWARE.md](FIRMWARE.md#battery-level).

## 16. Line up heat and picture

The night camera and the heat sensor sit 22 mm apart, and in every camera they look in slightly different directions. This step brings both pictures together. The numbers in the program fit our camera. Yours will be a little different.

You need the PC tool from [FIRMWARE.md](FIRMWARE.md#pc-tool), over USB (on/off button off) or over Wi-Fi. Replace `COM3` with your port.

1. `python thermalcam.py --port COM3 mode fusion`
2. Hold your hand up about half a metre in front of the camera, or let somebody stand two metres away. Look where the glow lies compared to the outline.
3. Move it:

   | The glow lies | Do this |
   |---|---|
   | too far left | make `heatx` larger |
   | too far right | make `heatx` smaller |
   | too high | make `heaty` larger |
   | too low | make `heaty` smaller |

   One step of 1 is one degree, about 3.6 dots on the screen. Example: `python thermalcam.py --port COM3 set heatx=-4.5 heaty=2`. `get` shows the numbers that are set. The camera keeps them when it is switched off.
4. If upright things lean on the screen, turn the picture: `set level=2` turns it clockwise by 2 degrees. -6 to 6 is possible.
5. **Then always:** `python thermalcam.py --port COM3 stripes learn`. Point the camera away from bright lamps and windows. In 2 seconds it measures the faint upright stripes of its own camera chip and takes them out of every picture from then on. A new camera does not know them yet, and it does not measure them by itself. The answer `ok stripes ...` means done. `error: stripes -2` means that it was too bright: try again in a darker direction. Repeat this step whenever you change `zoom`, `heatx`, `level` or `desk`.

Sideways the camera corrects the rest by itself within a second or two, using the outlines of warm things. Closer than half a metre a small offset is normal.

## 17. Check the temperature

Melting ice is the one temperature that everybody has at home: 0 °C.

1. Let the camera run for at least 5 minutes, until `WARMING UP` is gone.
2. Fill a wide, flat bowl with crushed ice and a little cold water. No salt. Stir, wait a minute, stir again.
3. Mode THERMAL, 20 cm above the middle of the bowl, straight down. Hold still for 5 seconds.

**You should see** a SPOT between -3 and +3 °C. The maker of the sensor promises ±2 °C in the middle, and the bowl can add a little.

If it is off by more than 1 °C every time you try, you can correct it. Over USB that is only allowed with the on/off button off. While the camera runs on its battery, write `--port wifi` instead of `--port COM3`:

1. `python thermalcam.py --port COM3 heat zero=0`, so that no older correction counts.
2. Measure once more. Multiply what you read by 0.6 and send the result: for a reading of +2.0 that is `python thermalcam.py --port COM3 heat zero=1.2`.

3. Measure again. This takes off most of the error, on purpose not all of it, because a part of it may come from the bowl. `heat zero=0` takes the correction back. Don't use it for more than 5 degrees: then something else is wrong.

## 18. In case you need it: a capacitor against lines

On battery power, thin horizontal lines can run across the picture, above all while you move and when it is dark. On USB power they are gone. They come from the booster: it delivers its 5 V in small pushes, and the camera chip shows them. The program takes out most of it. In case the rest disturbs you, a capacitor at the output of the booster can calm the 5 V. It stores a little charge and fills the gaps between the pushes.

**We have not used it in our own camera.** By our calculation the lines should become clearly weaker, but we can't promise it.

![Capacitor at the booster](../hardware/wiring/10_capacitor_optional.png)

You need one of these two:

- one electrolytic capacitor of **470 µF, 16 V or 25 V, "low ESR"** (some shops say "low impedance"),
- or five of **100 µF, 16 V or more**, side by side. Many starter kits have them.

1. Button off, both USB cables out, battery out. Take off the back cover and lay the screen aside. Lift the hot glue off the pads VOUT+ and VOUT-, but leave the drop on the brass screw alone.
2. Find minus: it is the side with the stripe, and the short leg.
3. Solder a short black wire to the minus leg and a short red one to the plus leg, about 5 cm each. With five small ones, all short legs go to the black wire and all long legs to the red one:

   ![Five capacitors in a row, in four steps](images/capacitor_row.jpg)

4. Cover all bare metal with heat-shrink tube or tape. Black and red must never touch.
5. Solder the black wire to **VOUT-** and the red one to **VOUT+**. The wires that are there already stay.
6. Beep test from VOUT+ to VOUT-. A short chirp is right. A steady beep is a short: find it before you go on.
7. Battery in, button on, case still open. The screen comes on, the meter shows 4.75 to 5.05 V from VOUT+ to VOUT-, and after five minutes the capacitor and the booster are not hot.
8. Button off, battery out. Glue the capacitor flat against the side wall above the booster and cover the pads with hot glue again. Then battery in, screen and back cover on.

   ![The place for the capacitors](images/capacitor_place.jpg)

**If the camera does not start, restarts by itself, or the capacitor gets warm:** button off at once, battery out, and take the capacitor off again. The most likely cause is the stripe on the wrong side.

---

That is all. How to use the four modes is in the [README](../README.md#controls), settings and updates are in [FIRMWARE.md](FIRMWARE.md), and if something does not work, look into [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
