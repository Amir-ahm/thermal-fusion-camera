# Wiring

This page shows which wire goes where: first the whole circuit, then a table with every connection, then one picture for each part.

The pictures are numbered along the way of the current, from the battery to the parts. For building, a different order is better, because you can then test every part on USB power before the battery comes in: 3, 4, 5, 6, 7, 8, then 1, 2 and 9. The [building guide](../../docs/BUILD.md) takes you through it step by step.

Four rules for the whole page:

- Take the battery out and unplug USB before you solder or move a wire.
- Set the booster to 5.0 V before you connect anything to it. It can arrive set much higher. Picture 2 shows how.
- The heat sensor gets 3.3 V, never 5 V.
- Never plug USB into the main board while the on/off button is on. The computer and the booster would both feed the same 5 V line.

## How to read the pictures

- Red is plus (battery and 5 V), black is minus (GND), orange is 3.3 V. Every signal has a colour of its own, the same in all pictures. Your wires will have other colours. That does not matter as long as both ends are right.
- A small bridge means that two wires cross without touching. A dot means that they are soldered together.
- Pins with grey names are not used in that picture.
- The main board is drawn from the side with the camera socket, antenna at the top. The names are printed on this side, but the pins stick out on the other one. When you look at the pins, left and right are swapped. Go by the names.
- The booster and the screen are turned so that the wires run straight. On yours the print is upside down in this position.
- Beside each picture lies the same picture as `.svg`. It stays sharp when you zoom in or print it.

## The whole circuit

![The whole circuit: battery, charger, on/off button, booster, the three shared joints, main board, screen, heat sensor, night camera, trigger button, night lights and battery level](00_overview.png)

The main board has two USB-C sockets. Use the one marked UART for the computer. The name is printed on the back of the board. It is the socket beside the pin GND.

## Every connection

"Thick" means 22 AWG wire. All other wires can be jumper wires.

| From | To | Colour | Why |
|---|---|---|---|
| **1. Battery and charger** | | | |
| Battery holder, red wire | Charger, B+ | red | Plus of the battery. The holder's own wire |
| Battery holder, black wire | Charger, B- | black | Minus of the battery. The holder's own wire |
| **2. On/off button and booster** | | | |
| Charger, OUT+ | On/off button, one wire | red, thick | The button is a gap in the plus line |
| On/off button, other wire | Booster, VIN+ | red, thick | Button pressed in: the booster gets the battery voltage |
| Charger, OUT- | Booster, VIN- | black, thick | Minus goes straight across, it is not switched |
| **3. Shared joints** | | | |
| Booster, VOUT+ | 5 V joint | red, thick | 5.0 V for all parts that need it |
| Booster, VOUT- | GND joint | black, thick | Ground, the common minus of all parts |
| 5 V joint | Main board, 5V | red | Feeds the main board |
| GND joint | Main board, GND | black | Ground |
| Main board, 3V3 | 3V3 joint | orange | The main board makes these 3.3 V itself |
| **4. Screen** | | | |
| 5 V joint | Screen, VCC | red | Feeds the screen |
| GND joint | Screen, GND | black | Ground |
| Main board, pin 41 | Screen, CS | blue | Tells the screen that the data is meant for it |
| Main board, pin 38 | Screen, RESET | brown | Restarts the screen |
| Main board, pin 42 | Screen, DC/RS | purple | Tells commands and picture data apart |
| Main board, pin 40 | Screen, SDI(MOSI) | light blue | The picture data |
| Main board, pin 39 | Screen, SCK | yellow | The clock for the picture data |
| 3V3 joint | Screen, LED | orange | The light behind the picture |
| **5. Heat sensor** | | | |
| 3V3 joint | Heat sensor, VCC | orange | Power: 3.3 V, never 5 V |
| GND joint | Heat sensor, GND | black | Ground |
| Main board, pin 21 | Heat sensor, SDA | white | The measured temperatures |
| Main board, pin 47 | Heat sensor, SCL | green | The clock for this data |
| **6. Night camera** | | | |
| Night camera, ribbon | Main board, camera socket | its own ribbon | Power, control and picture in one ribbon |
| **7. Trigger button** | | | |
| Main board, pin 14 | Trigger button, one wire | light green | A press joins pin 14 to ground |
| GND joint | Trigger button, other wire | black | Ground |
| **8. Night lights** | | | |
| 5 V joint | LED 1, + (long leg) | red | 5 V for both lights, one after the other |
| LED 1, - (short leg) | LED 2, + (long leg) | turquoise | From light to light |
| LED 2, - (short leg) | 100 ohm resistor, one end | turquoise | The resistor holds the current at about 20 mA. For LEDs made for 20 mA take 150 ohm |
| 100 ohm resistor, other end | Transistor, leg C | turquoise | The transistor closes the way to ground |
| GND joint | Transistor, leg E | black | Ground |
| Main board, pin 2 | 1 kilohm resistor, one end | pink | Pin 2 switches the transistor |
| 1 kilohm resistor, other end | Transistor, leg B | pink | The resistor limits the current out of pin 2 |
| **9. Battery level** | | | |
| Booster, VIN+ | Upper 100 kilohm resistor, outer end | red | The battery voltage, after the button |
| Middle of the two 100 kilohm resistors | Main board, pin 1 | grey | Half of the battery voltage, safe for pin 1 |
| GND joint | Lower 100 kilohm resistor, outer end | black | Ground |
| **10. Capacitor, only in case you need it** | | | |
| Booster, VOUT+ | Capacitor, + (long leg) | red | Fills the gaps between the pushes of the booster |
| Booster, VOUT- | Capacitor, - (short leg) | black | Minus is the side with the stripe |

These pins stay free: SDO(MISO) and the five touch pins of the screen (their names begin with T_), the two pads beside the USB-C socket of the charger, and all pins of the main board that are not in the table. The memory card slot of the main board stays empty, because the screen uses the same pins.

## 1. Battery and charger

![Battery holder with its red wire on B+ and its black wire on B- of the charger](01_battery_and_charger.png)

The charger fills the battery from USB-C. It also cuts the battery off before it is drained too far, and in a short circuit.

- Hold the charger with the USB-C socket down and the parts facing you. The pads at the top are then OUT+, B+, B-, OUT-, from left to right. Compare with the names printed on your board.
- Red wire of the holder to B+, black wire to B-. The spring in the holder is the minus end.
- Never join B- and OUT-. The protection of the battery sits between them.
- Test: with the battery in, B+ to B- and OUT+ to OUT- both show the voltage of the battery, 3.0 to 4.2 V. If only OUT shows nothing, look for a short first. Then give the charger USB-C power once, unplug it and measure again.

## 2. On/off button and booster

![Charger, on/off button and booster, with a multimeter at the output of the booster](02_power_button_and_booster.png)

The booster turns the 3.0 to 4.2 V of the battery into steady 5.0 V. The button opens and closes the plus line in front of it.

- The button has no plus and minus. Its red wire and its black wire both belong to the plus line, and either one can go to either side.
- The button goes through a hole in the case later. Put a plug and a socket into each of its two wires, so that you can take it off again. [Step 9](../../docs/BUILD.md#9-set-the-booster-to-50-v) of the building guide says how.
- The booster can arrive set far too high. Ours showed 16.1 V. Set it to 5.0 V as in the picture, before anything is connected to VOUT+ and VOUT-.
- Lock the screw with a drop of hot glue. If it moves later, the voltage can climb and destroy the screen and the main board.
- Test: VIN+ to VIN- shows the voltage of the battery with the button on and 0 V with the button off. VOUT+ to VOUT- shows 4.95 to 5.05 V with the button on, also after the glue is hard.

## 3. Shared joints

![The three joints: 3V3 with 3 wires, GND with 7 wires, 5 V with 4 wires, and how to make a joint in four steps](03_shared_joints.png)

The main board has one pin for 3.3 V, one for 5 V and one for ground that you use here, but several parts need them. So the wires that share a pin are soldered together.

- An end that goes onto a pin gets a socket. An end that goes into a socket gets a pin. An end that waits for a later step should be a socket, because its metal is hidden inside the plastic.
- Write a name on each joint at once. They look alike, and a plus joint on a GND pin is a short circuit.
- Test: meter on the beep mark, nothing plugged in. Every end of a joint beeps with every other end of the same joint. Between two joints there is no beep.

## 4. Screen

![Eight wires from the main board and the joints to the screen](04_screen.png)

Three wires for power, five for the picture.

- Go by the printed names, not by the position.
- Keep the memory card slot of the main board empty. It uses the pins 38 to 40, too.
- Test: USB cable into the main board, on/off button off. The screen lights up and shows the start screen. If it stays dark or anything gets warm, pull the cable out and compare every wire.

## 5. Heat sensor

![Four wires from the heat sensor to pins 21 and 47, the GND joint and the 3V3 joint](05_heat_sensor.png)

It measures heat at 32 x 24 points. Our board is marked MLX9064X; the sensor on it is an MLX90640.

- VCC goes to the 3V3 joint. The wire for it in the sensor's cable is red, but it does not belong on 5 V. The sensor would then put 5 V on pins 21 and 47, which is too much for the main board.
- In our cable white is SDA, green is SCL, black is GND and red is VCC. If yours is different, go by the names printed beside the white socket.
- Never touch SDA or SCL with GND or 5 V while the sensor is on, not even as a test. That can damage the calibration stored in it.
- Test: the start screen says "Thermal OK", and your hand shows up warm. "Thermal NOT FOUND" means that SDA and SCL are swapped or that a plug is loose. Swapping these two breaks nothing.

## 6. Night camera

![The night camera on the main board, its ribbon in the camera socket, and the lock of the socket in three steps](06_night_camera.png)

It replaces the camera that came with the main board and uses the same socket.

- The black bar in the white socket is the lock. Pull it about 1 mm towards the antenna before you take a ribbon out or put one in.
- The white line and the print on the ribbon face you. The metal contacts face the board.
- In the finished camera the main board sits right behind the night camera, so its short ribbon is long enough. An extension board with a flat cable is only useful if you want to test the camera away from the main board.
- Test: the start screen says "Camera OK", and a sharp picture appears. "Camera NOT FOUND" means that the ribbon is not in straight, not in far enough or the wrong way up.

## 7. Trigger button

![Trigger button between pin 14 and the GND joint](07_trigger_button.png)

A click changes the mode. Holding it for about half a second freezes the picture, holding it for 3 seconds switches Wi-Fi on or off.

- This is the button that springs back by itself. Either of its two wires can go to either place.
- Look twice before you push the plug on. The pin beside 14 is 5V, and there every press would be a short circuit.
- Test: with the meter on the beep mark, the button beeps only while you press it. If a press does nothing on the camera, a plug is loose or pin 14 is joined to ground all the time.

## 8. Night lights

![Two infrared LEDs, a 100 ohm resistor, the transistor and a 1 kilohm resistor to pin 2](08_night_lights.png)

Two infrared LEDs light the scene for the night camera. Pin 2 cannot deliver enough current for them, so it switches a transistor.

- The long leg of an LED is plus. The 100 ohm resistor holds the current at about 20 mA. Never leave it out. Our LEDs may carry 30 mA. If yours are made for 20 mA, like the ones linked in the [parts list](../BOM.md#small-parts), take 150 ohm.
- With the flat face towards you and the legs down, our transistor has E, B, C from left to right. Other makers swap E and C. [Step 7](../../docs/BUILD.md#7-night-lights) of the building guide shows how to find the legs with a meter.
- Put the 1 kilohm resistor close to pin 2. If the wire behind it ever touches GND, the pin takes no harm.
- Cover every solder joint with heat-shrink tube, or insulate it with hot glue. The LEDs themselves stay uncovered.
- Test: look at the LEDs through the camera of a phone. Both glow in every mode, as soon as the night camera is found. If both stay dark, an LED is the wrong way round or a joint is open. `NO LIGHTS` on the screen means that the way from pin 2 to leg B is open or touches GND.

## 9. Battery level

![Two 100 kilohm resistors between VIN+ of the booster and the GND joint, the middle on pin 1](09_battery_level.png)

Two equal resistors halve the voltage of the battery, so that pin 1 can measure it.

- Battery out and USB out first. Solder the upper wire to VIN+ of the booster, after the on/off button. Then the resistors use nothing while the camera is off.
- Only the middle goes to pin 1. The battery or 5 V straight on this pin can destroy it.
- Cover all three joints, each on its own, and keep the resistors away from the output of the booster.
- Test: the lower right corner of the screen shows the charge in percent, after 8 seconds of `--%`. `BAT?` means that there is no voltage at pin 1. While only USB feeds the camera, that is normal.

## 10. In case you need it: capacitor against lines

![Capacitor at the output of the booster, its stripe on VOUT-, and the same with five small ones in a row](10_capacitor_optional.png)

On battery power thin lines can run across the picture, because the booster delivers its 5 V in small pushes. A capacitor at its output can make them weaker. We have not used it in our own camera, so it is not in the picture of the whole circuit.

- One capacitor of 470 µF, 16 V or 25 V, "low ESR". Or five of 100 µF side by side: all short legs on the black wire, all long legs on the red one.
- The stripe is minus and goes to VOUT-. The wrong way round a capacitor gets hot and can burst.
- Not more than 1000 µF in all. More strains the booster and a USB port each time you switch on.
- Test: a short chirp from VOUT+ to VOUT- with the meter on the beep mark, no steady beep. Then 4.75 to 5.05 V with the button on, and the capacitor stays cool. [Step 18](../../docs/BUILD.md#18-in-case-you-need-it-a-capacitor-against-lines) of the building guide goes through it.
