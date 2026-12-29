// Settings of the Thermal Fusion Camera: the pins you wire, everything you may change, and the pins that
// are fixed by the main board. Open this file first when you build your own camera.
//
// The values are those of the reference build. With the same parts they fit as they are, except for four
// that depend on how your camera is glued and wired: HEAT_X, HEAT_Y, BAT_TRUE and BAT_LOSS. The notes
// above them say how to measure your own. The camera also works without that, only less exactly.
//
// After a change, compile and upload the program again. Commands such as "get" and "set" go to the camera
// over USB (115200 baud, one per line, for example from the serial monitor of the Arduino IDE), or with
// tools/thermalcam.py.
#pragma once

// --- Pins you wire ---
// The numbers are the GPIO numbers of the main board. GPIO 38 to 40 also lead to the board's memory card
// slot: leave that slot empty.
#define PIN_TFT_SCK  39  // screen: SCK
#define PIN_TFT_MOSI 40  // screen: SDI (MOSI)
#define PIN_TFT_CS   41  // screen: CS
#define PIN_TFT_DC   42  // screen: DC/RS
#define PIN_TFT_RST  38  // screen: RESET
#define PIN_SDA      21  // heat sensor: SDA
#define PIN_SCL      47  // heat sensor: SCL
#define PIN_TRIGGER  14  // trigger button; its other wire goes to GND
// The next two pins are also used to measure a voltage. Only GPIO 1 to 10 can do that while Wi-Fi is on,
// and the camera takes 4 to 10. If you have to move one of them, GPIO 3 is the only other choice.
#define PIN_IR_LED  2  // night lights: through 1 kilohm to the base of the transistor
#define PIN_BATTERY 1  // battery gauge: between the two 100 kilohm resistors

// --- Screen ---
// Which way round the screen is built in. 1 = its row of 14 pins is on the right when you look at the
// screen, as in the reference build. 3 = the row is on the left. If everything stands on its head, use
// the other one.
#define TFT_ROTATION 1
#define TFT_INVERT   0  // 1 if the colours look like a photo negative
#define TFT_SWAP_RB  0  // 1 if red and blue are swapped (warm things look blue)
// Speed of the wires to the screen. The data sheet of the screen chip promises only 15 MHz; 40 MHz works
// in the reference build. If you see stray dots or a white screen, use 20000000. A picture then needs
// 95 ms to reach the screen instead of 47, so there are at most 10 a second. Don't go above 40 MHz.
#define TFT_SPI_HZ 40000000

// --- Camera ---
// Clock of the camera chip. 11 MHz gives 14 pictures a second. A slower clock gives fewer; at 12 MHz the
// chip draws a fine grid into the picture. The light control (camera_chip.h) and the timing of the heat
// picture (heat_sensor.h) count on 11 MHz, so leave it unless you adapt them too.
#define CAM_XCLK_HZ 11000000
// Frequency of the mains: 50 in the UK and Europe, 60 in North America. Lamps flicker with it, and the
// exposure is matched to that. With the wrong number, light and dark bands lie across the picture in lamp
// light.
#define MAINS_HZ 50

// --- Heat sensor ---
// 16 half pictures a second. Leave it: the waiting and the averaging in heat_sensor.h are made for this
// rate.
#define THERMAL_HZ MLX90640_16_HZ
// Emissivity: how well a surface gives off its heat, from 0 to 1. Skin has 0.98, water 0.96 to 0.98,
// wood, paper, plaster and paint 0.90 to 0.95. A smaller number moves every reading further away from the
// temperature of the room: warm things read warmer, cold things colder. Shiny metal cannot be measured,
// it mirrors the heat of other things.
#define HEAT_E 0.96f
// Speed of the wires to the heat sensor. Use 400000 if the heat picture shows faults or the sensor drops
// out.
#define I2C_HZ 800000

// --- Look of the picture ---
// FUSION: things glow if they are at least this much warmer than their surroundings, in deg C. Smaller
// shows more, but also harmless warm patches; larger shows only what is clearly warm.
#define WARM_FROM 1.5f
// THERMAL and SCAN: how strongly the camera's edges are drawn on warm things. 0 = not at all, 256 = as
// strong as in the camera picture.
#define EDGE_LINES     220
#define USE_FAHRENHEIT 0  // 1 = the sidebar shows deg F. Answers to commands stay in deg C

// --- Battery ---
// 1 = the two resistors of the battery gauge are fitted. 0 = they are not. Then there is no percentage,
// no warning and no clean stop when the battery is empty, and the program does not know that it runs on a
// battery: the picture cleaning made for battery power stays off, so more lines and noise remain.
#define BATTERY_SENSE 1
// Corrects the gauge to your multimeter. In the reference build the meter showed 3.40 V where the camera
// read 3.30 V: 3.40 / 3.30 = 1.03. To measure your own:
//   1. Run the camera from its battery and connect it over Wi-Fi (tools/thermalcam.py). Never plug USB
//      into the main board while the on/off button is on.
//   2. Measure the voltage between VIN+ and VIN- of the booster with the meter.
//   3. Send "get" and read the number after "bat=", in volts.
//   4. New value = value here x meter / bat.
#define BAT_TRUE 1.03f
// Voltage that is lost between battery and booster (holder, button, wires) while the camera runs, in mV.
// The percentage is worked out from the voltage of the battery itself, which is higher than the gauge's
// by this much. In the reference build a full battery has about 4.17 V at rest, and "bat=" then says
// 3.78 V: 390 mV. To measure your own, set BAT_TRUE first. Charge the battery fully, measure its voltage
// with the camera off, then switch on and read "bat=" after a minute: the difference is your value.
// Larger = a higher percentage.
#define BAT_LOSS 390

// --- Trigger ---
#define LONG_PRESS_MS  400   // held this long (ms): the picture freezes, or runs again
#define RADIO_PRESS_MS 3000  // held this long (ms): Wi-Fi on or off

// --- Test of the night lights ---
// Every 10 seconds the camera feeds the pin of the night lights for a moment only through its weak
// pull-up and measures the voltage, in mV. With everything in place that is 700 to 800. More than
// LIGHTS_HIGH = the wire to the transistor is open, less than LIGHTS_LOW = it touches GND. Then the
// pin is switched off at once. After three such results in a row the sidebar says NO LIGHTS. An LED
// without contact changes the voltage only a little and may go unnoticed.
#define LIGHTS_LOW  500
#define LIGHTS_HIGH 1200

// --- Line-up of camera and heat sensor ---
// The two lenses are glued in by hand, so in every build they look in slightly different directions.
// HEAT_X and HEAT_Y tell the program where the heat belongs in the camera picture. The numbers here are
// measured on the reference build. To find your own:
//   1. Send "mode fusion".
//   2. Hold a hand 0.5 to 1 m in front of the camera, inside the four white corners on the screen.
//   3. Change both numbers until the glow lies on the hand, for example "set heatx=-4.5 heaty=1". A
//      larger heatx moves the glow to the right, a larger heaty moves it down, by 3.6 dots of the screen
//      per degree. Wait 2 seconds after each change: for near things the program also moves the heat
//      sideways by itself.
//   4. Check it with a person at 2 to 3 m, then write the two numbers here.
//
// All settings from ZOOM to LEVEL can be changed like this while the camera runs; the name for "set"
// stands in brackets. The board keeps them without power, until you send "defaults" or upload a program
// in which one of these numbers is different.
//
// After a change of zoom, heatx, level or desk send "stripes learn" once: the camera then measures its
// own faint column pattern for the new part of the lens. It takes about 2 seconds; don't point the camera
// at a lamp meanwhile.

// (zoom) How much of the 160 degree lens is on the screen, in all modes: 1 = all of it, 3 = the closest
// view.
#define ZOOM 1.6f
// (desk) 0 = the finished camera: the lens looks away from you. 1 = for tests on a table with lens and
// screen both towards you: the picture is reversed like in a mirror, and the screen is turned by
// 180 degrees.
#define DESK 0
// (heatx, heaty) The heat sensor looks this many degrees further right and further down than the camera;
// minus = left and up.
#define HEAT_X -5.2f
#define HEAT_Y 1.5f
// (heatw, heath) What the heat sensor covers, in degrees from left to right and from top to bottom. The
// program is made for the 55 x 35 degree type of the MLX90640, not for the 110 degree type.
#define HEAT_W 55.0f
#define HEAT_H 35.0f
// (level) Turns the finished picture clockwise by this many degrees, -6 to 6. Use it if upright things
// lean on the screen because the camera sits a little crooked in its ring.
#define LEVEL 0.0f
// Belongs to the 160 degree lens: dots of the camera chip (1600 x 1200) per degree in the middle of the
// picture. A lens with a narrower view needs a larger number.
#define DOTS_PER_DEG 8.9f

// Which way round the two parts are glued into the sensor bar. These values are right when the main board
// hangs down behind the bar with its USB sockets at the bottom. If one of the two pictures is mirrored or
// stands on its head, change its value here.
#define CAM_HMIRROR    0  // 1 = swap left and right of the camera picture
#define CAM_VFLIP      0  // 1 = swap top and bottom of the camera picture
#define THERMAL_FLIP_X 0  // 1 = swap left and right of the heat picture
#define THERMAL_FLIP_Y 1  // 1 = swap top and bottom of the heat picture

// --- Camera pins (fixed by the board) ---
// The connections between the processor and the camera socket of the Freenove ESP32-S3 WROOM CAM. They
// only change with another main board.
#define CAM_XCLK  15  // clock for the camera chip
#define CAM_SIOD  4   // its settings: data
#define CAM_SIOC  5   // its settings: clock
#define CAM_D0    11  // the picture, 8 bits at a time
#define CAM_D1    9
#define CAM_D2    8
#define CAM_D3    10
#define CAM_D4    12
#define CAM_D5    18
#define CAM_D6    17
#define CAM_D7    16
#define CAM_VSYNC 6   // a new picture begins
#define CAM_HREF  7   // a row is being sent
#define CAM_PCLK  13  // one beat for every byte
