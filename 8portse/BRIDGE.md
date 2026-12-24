# 8Port/SE USB-MIDI bridge

An Arduino sits between the 8Port/SE and your computer and appears as a USB MIDI device called
"8Port-SE Bridge". No driver is needed.

**Status:** compiles for Micro and Leonardo and passes the simulated tests listed at the end.
It runs on an Arduino Leonardo: the Mac shows all 10 outputs and 9 inputs, and the bridge keeps
responding when MIDI is sent with no 8Port/SE attached. With a real 8Port/SE it
passes the RAM test, and 610 of 610 commands sent from the Mac over USB MIDI got the correct reply.
A cable from OUT 8 to IN 8 returned all 17,925 bytes and 400 clocks correctly, at full MIDI speed, including an
8 KB sysex. A note sent to each of OUT 1-7 was heard
on the connected instruments. The inputs were checked by hand and
looked good. Heavy traffic on several ports at once has not been measured on the real unit.

## Parts

- Arduino Micro, Arduino Leonardo, or a Pro Micro in the **5 V / 16 MHz** version.
  Do not use a 3.3 V board (Pico, ESP32, most Teensys) with this wiring.
- DB25 **female** connector, the same as the printer port on a PC. Your existing cable plugs into it.
- Short wires; keep them under about 15 cm.

## Wiring

| Signal | DB25 pin | Arduino pin |
|---|---|---|
| D0 | 2 | 2 |
| D1 | 3 | 3 |
| D2 | 4 | 4 |
| D3 | 5 | 5 |
| D4 | 6 | 6 |
| D5 | 7 | 7 |
| D6 | 8 | 8 |
| D7 | 9 | 9 |
| STROBE | 1 | 10 |
| AUTOFD | 14 | 0 (RX) |
| INIT | 16 | 1 (TX) |
| SELECT IN | 17 | A0 |
| BUSY | 11 | A1 |
| PAPER END | 12 | A2 |
| ERROR | 15 | A3 |
| Ground | 18 to 25, all joined | GND |

![Arduino Leonardo with a prototyping shield, wired to a DB25 connector with the printer cable plugged in](../images/arduino-wiring.jpg)

*A working build. Go by the table above, not the photo: all the wires are the same colour.*

Leave DB25 pins 10 and 13 unconnected. For D0-D7 the DB25 and Arduino numbers are the same.

Before connecting the 8Port/SE, check with a meter that no two neighbouring DB25 pins are shorted,
except the grounds.

## Load the firmware

Do this with the 8Port/SE unplugged. Find the port, then upload from this folder:

```bash
arduino-cli board list
```

```bash
arduino-cli compile --upload -b arduino:avr:leonardo -p /dev/cu.usbmodemXXXX .
```

Use `arduino:avr:micro` for an Arduino Micro; `arduino:avr:leonardo` also suits a Pro Micro. You can also open `8portse.ino` in the Arduino IDE.

## First test

1. Unplug the Arduino's USB and switch the 8Port/SE off. Connect the printer cable.
   The 8Port/SE readme warns never to connect it with power on.
2. Switch the 8Port/SE on, then plug in the Arduino's USB.
3. Open a serial monitor and press Enter:

   ```bash
   arduino-cli monitor -p /dev/cu.usbmodem8PSE1
   ```

   Expect `8Port/SE connected` and five delay values. The board's LED is on when connected
   (a Pro Micro has no such LED).
4. Type `t` and Enter. A good unit answers `F0 00 00 37 02 1F 00 14 07 0F F7`.
5. Open Audio MIDI Setup, choose Window > Show MIDI Studio, and look for the bridge.
6. Play a note to `Out 1`, then try each output and input.

If something fails, type `d` and Enter for the wiring self-test. It changes no stored settings.
Each line shows two numbers. A connected line starts with a small number, because the 8Port/SE pulls it
up. `255 / 255` means nothing pulls it up: the wire may be open, or the 8Port/SE may have no pull-up there.
On the tested unit every line shows `0 / 255`, so `255 / 255` most likely means an open wire. Short circuits
are listed too.

To prove each wire, use the live check. Unplug the cable from the 8Port/SE, plug in only the Arduino's USB,
and type `c`. Touch a jumper from Arduino GND to one pin at a time at the far end of the cable. The monitor
names the line it sees: `LOW   D3 (DB25 5)`. Any key stops it. Type `e` for a raw signal capture.

| Symptom | Check |
|---|---|
| `8Port/SE not found` | Power, ground, INIT, D0, AUTOFD and BUSY |
| Connected, but no reply to `t` | STROBE, SELECT IN, PAPER END, ERROR, D1-D7 |
| Reply has wrong bytes | D0 and D1, PAPER END and ERROR swapped, or wires too long |
| Port names missing or old | Remove the greyed-out device in MIDI Studio, then replug |

## Ports

| Computer sends to | Goes to |
|---|---|
| Out 1 to Out 8 | MIDI OUT 1-8 |
| Control | Commands to the 8Port/SE itself, listed in [COMMANDS.md](COMMANDS.md) |
| Broadcast | All MIDI OUTs at once |

| Computer receives from | Source |
|---|---|
| In 1 to In 8 | MIDI IN 1-8 |
| Sync | Command replies, MIDI Time Code, footswitch |

The names come from the bridge; some software may show plain port numbers instead. In Max on a Mac they look
like this:

| Inputs | Outputs |
|---|---|
| <img src="../images/midi-inputs.jpg" width="300" alt="Input list in Max: 8Port-SE Bridge In 1 to In 8, and Sync"> | <img src="../images/midi-outputs.jpg" width="300" alt="Output list in Max: 8Port-SE Bridge Out 1 to Out 8, Control and Broadcast"> |

IN 8 and OUT 8 are on the front of the 8Port/SE:

![Front panel of the 8Port/SE](../images/8port-se-front.jpg)

## Good to know

- The 8Port/SE can route a MIDI IN straight to its MIDI OUTs, without the computer. On the tested unit IN 8
  goes to OUT 1-7. If your music software also echoes IN 8 to those outputs, notes will play twice.
- If you switch the 8Port/SE off and on, press the Arduino's reset button (or replug its USB).
  A quick power cycle while idle can go unnoticed.
- If the unit stops accepting data for 15 seconds, the bridge resets it and reconnects. The wait is
  long because storing a program can take several seconds.
- Avoid sending large sysex dumps to several outputs at once at first. The Windows driver sent one
  sysex buffer at a time; the bridge can interleave them, and how the 8Port/SE handles that is not known.
- Maximum speed with several ports busy at once has not been measured.

## Tests

```bash
cc -I. test/test_bridge.c bridge.c mq8pse.c -o /tmp/test_bridge && /tmp/test_bridge
```

This covers all outputs and inputs, running status, sysex, real-time messages, a stalled host,
reconnecting, and the USB descriptors. Separately, the port code was compared with the original driver
running in an emulator, and the pin map was compared with Arduino's board files.
