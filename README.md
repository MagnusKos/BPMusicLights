# BPMusicLights

A phone connects to this thing over Bluetooth and plays music. There is no
speaker. The device takes the audio samples from the stream, watches for
the beat, and blinks a strand of 50 RGB pixels in time with the music.

## Hardware

ESP-WROOM-32 dev board (FCC ID 2AC7Z-ESPWROOM32). The chip is an
ESP32-D0WDQ6, silicon revision v1.0, confirmed with esptool. Revision v1.0
is the ordinary mass production silicon, and it has Bluetooth Classic,
which is the whole point: the phone pairs like with a BT speaker and any
app can play to it. An ESP32-S3 was considered first and dropped, it is
BLE only and cannot receive A2DP.

Lights: 50 RGB bulbs on a 5V string. Each bulb is a 4-pin RGB LED on a
small PCB with a WS2811 driver, bulbs chained in series over 3 wires.
One bulb is one addressable pixel, so full per-bulb RGB control.

Power: external 5V PSU, 3A or better. 50 pixels at full white is about
3A. Only data and ground go to the ESP32.

## Wiring

Data from a GPIO through a 330 to 470 ohm resistor into the string input.
Usable pins: 16, 17, 18, 25, 26, 27. Stay away from strapping pins
(0, 2, 12, 15). Find the input end of the string first, there is usually
an arrow on the pixel PCBs showing the data direction.

The PSU ground and the ESP32 ground must be connected, otherwise the data
signal has no reference.

3.3V data into 5V pixels is below the datasheet threshold but works in
practice. If pixels glitch, a 74AHCT125 level shifter fixes it. Not
needed so far.

Keep the pixel wiring away from the board antenna. WS281x data lines
radiate noise into the 2.4GHz band, which is where the Bluetooth lives.

If the last bulbs dim on bright scenes, feed 5V into the far end of the
string as well.

## Software

Nothing written yet. The plan is Arduino core, the ESP32-A2DP library to
receive the stream as PCM, beat detection on the samples, and the RMT
peripheral to clock out pixel data, since RMT is nearly free in CPU
terms. No audio output happens here, so I2S stays unused.

## Status

Feasibility checked, all parts on hand, nothing works yet.
