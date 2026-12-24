# 8Port/SE USB Bridge

Use a Music Quest / Opcode **8Port/SE** MIDI interface on a modern computer. The 8Port/SE was made for a PC's
parallel printer port. This project puts a small Arduino in between, which appears as a standard USB MIDI
device with 8 inputs and 8 outputs. No driver to install.

![A Music Quest 8Port/SE in a rack, with its green COMPUTER light on](images/8port-se-front.jpg)

```
Computer --USB--> Arduino Leonardo --DB25 printer cable--> 8Port/SE --> 8x MIDI IN, 8x MIDI OUT
```

## Status

Working on a real 8Port/SE with an Arduino Leonardo and a Mac:

- RAM test passes, and 610 of 610 commands over USB MIDI got the correct reply.
- OUT 8 to IN 8 with a cable: 17,925 bytes and 400 clocks correct at full MIDI speed, including an 8 KB sysex.
- OUT 1-7 and the inputs were checked by hand with connected instruments.

Not measured yet: heavy traffic on several ports at once. Windows and Linux have not been tried; it is
a class-compliant USB MIDI device, so they should not need a driver either.

## Photos

The Arduino Leonardo with a prototyping shield, wired to the DB25 connector. The printer cable goes to the 8Port/SE.

![Arduino Leonardo wired to a DB25 connector with a printer cable plugged in](images/arduino-wiring.jpg)

The bridge's ports as they appear in Max on a Mac:

| Inputs | Outputs |
|---|---|
| <img src="images/midi-inputs.jpg" width="300" alt="Input list in Max: 8Port-SE Bridge In 1 to In 8, and Sync"> | <img src="images/midi-outputs.jpg" width="300" alt="Output list in Max: 8Port-SE Bridge Out 1 to Out 8, Control and Broadcast"> |

## Control app

**[Open the control app](https://ichingxs4all.github.io/8Port-SE-USB-Bridge/control/)** or
[try the demo](https://ichingxs4all.github.io/8Port-SE-USB-Bridge/control/?demo), which needs no hardware.

It is a control panel for the 8Port/SE that runs in Chrome or Edge. Choose Connect, and allow MIDI with system
exclusive messages. To use it without internet, download [control/index.html](control/index.html) and open that.

- **Routing:** a matrix of all inputs and outputs. Each link can be filtered by message type and MIDI channel, and
  can shift channels. Ports can be given names.
- **Programs:** load the 8 user and 8 factory programs, and store changes in a user program.
- **SMPTE:** time code display, striping, sync mode, freewheel, output level, MTC destinations and user bits.
- **Footswitch:** what it sends and where.
- **Tools:** backup to a file, memory and ROM tests, a message log and a box for sending sysex.

Changes work at once but are lost when another program is loaded, unless you store them. Footswitch actions
are the exception: the unit saves those immediately.

Connecting from Chrome on a Mac, reading, routing and the tests were checked on a real unit. Loading and storing programs, SMPTE striping and
changing the footswitch have only been tested with the built-in simulator.

## What you need

- A **5 V, 16 MHz** ATmega32U4 board: Arduino Leonardo, Arduino Micro, or the 5 V Pro Micro. Only the Leonardo
  has been tested. Do not use a 3.3 V board with this wiring.
- A DB25 female connector, 15 signal wires and ground.
- The 8Port/SE with its power supply and printer cable.

## Start here

Follow [BRIDGE.md](8portse/BRIDGE.md): wiring, uploading, first test and troubleshooting. The firmware has a
built-in wiring self-test.

```bash
arduino-cli compile --upload -b arduino:avr:leonardo -p /dev/cu.usbmodemXXXX 8portse
```

## What is in here

| File | Contents |
|---|---|
| [8portse.ino](8portse/8portse.ino) | Firmware: pins, USB, main loop |
| [diag.ino](8portse/diag.ino), [raw.ino](8portse/raw.ino), [wires.ino](8portse/wires.ino) | Self-test, signal capture, live wire check |
| [mq8pse.c](8portse/mq8pse.c) | Portable C code for the 8Port/SE's printer-port protocol |
| [bridge.c](8portse/bridge.c), [usbdesc.h](8portse/usbdesc.h) | MIDI conversion and USB descriptors |
| [control/index.html](control/index.html) | Browser control app |
| [test_bridge.c](8portse/test/test_bridge.c) | Tests that run on a computer, without hardware |
| [PROTOCOL.md](8portse/PROTOCOL.md) | The printer-port protocol, worked out from the Windows driver |
| [COMMANDS.md](8portse/COMMANDS.md) | The unit's sysex commands: routing, programs, diagnostics |

## Disclaimer

An independent hobby project, not connected with Opcode or Music Quest. Their names are used only to say
which hardware this works with. No original driver files are included. Check your wiring before you connect
the unit; you use this at your own risk.

## Licence

[MIT](LICENSE)
