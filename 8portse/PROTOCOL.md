# Music Quest / Opcode 8Port/SE: parallel port protocol

Reconstructed from `MIDIMQ8.386` (v1.5, 1996) and cross-checked with the DOS tools
`8PSEDIAG.EXE` and `8FIXPORT.EXE`, which are packed inside `Setup.EXE`.

Evidence labels: **[code]** read directly from the driver; **[inferred]** an interpretation.
Start-up, sending and receiving have since been confirmed on a real 8Port/SE.

## What each file does

| File | Role |
|---|---|
| `OEMSETUP.INF` | Windows 3.x install script; it only names the two files below |
| `MQ8PRTSE.DRV` | 16-bit Windows MIDI driver: setup dialog, MIDI API. No port I/O of its own; it calls the VxD |
| `MIDIMQ8.386` | 32-bit VxD: interrupt handler, queues, and all hardware access |
| `Setup.EXE` | Wise installer; also contains `SYSEX.TXT`, `8PSEDIAG.EXE`, `8FIXPORT.EXE` and the Patchbay program |

The VxD reads `port` (hex, e.g. 378) and `int` from section `[ME8PSE]` of `SYSTEM.INI`.

## Registers

Standard (SPP) printer port. No EPP, ECP or bidirectional mode is used. Base is 378, 278 or 3BC.
Values are register bits; pins marked * are inverted by the PC hardware.

| Register | Bit | Pin | Use |
|---|---|---|---|
| base+0 data | D0-D7 | 2-9 | TX byte; D1:D0 also select the receive bit pair |
| base+1 status | 7 (80) | 11* | 0 = received byte waiting. During a read: 1 = MIDI data, 0 = port tag |
| | 5 (20) | 12 | 1 = ready to accept a byte. During a read: data bit |
| | 3 (08) | 15 | 1 = receive ready. During a read: data bit |
| base+2 control | 0 (01) | 1* | TX strobe |
| | 1 (02) | 14* | Receive handshake: held at 1 while reading |
| | 2 (04) | 16 | 0 = reset, 1 = run |
| | 3 (08) | 17* | 1 = byte is data, 0 = byte is a port number |
| | 4 (10) | - | Enable printer port IRQ (pin 10) |

Resting state: control = `0C` (`1C` with IRQ on), data = `FF`. Below, `ctl` is that resting value.

## Port numbers on the wire

| Number | Sending | Receiving |
|---|---|---|
| 0-7 | MIDI OUT 1-8 | MIDI IN 1-8 |
| 8 | Control port (sysex commands) | Sync port (replies, MTC, footswitch) |
| FF | All MIDI OUTs, as used by 8PSEDIAG | - |

`SYSEX.TXT` counts differently: there 0 = computer and 1-8 = MIDI ports 1-8.

## Sending a byte [code]

The interface remembers the selected port, so step A is needed only when the port changes.

A. Select port `p`
1. Wait until status & 20 (the driver polls up to 4000 times, then gives up)
2. control = ctl & ~08
3. data = p | AA, then data = p; settle
4. control = (ctl & ~08) | 01; settle
5. control = ctl
6. data = p | AA, then data = FF; settle

B. Send byte `b`
1. Wait until status & 20
2. data = b | AA, then data = b; settle
3. control = ctl | 01; settle
4. control = ctl
5. data = b | AA, then data = FF; settle

The `| AA` step changes the lines in two stages, presumably to limit crosstalk [inferred].
Interrupts are off within each step.

## Receiving a byte [code]

A byte is waiting when (status & 88) == 08. It arrives as four pairs of bits:

| Step | Write | Status bit 5 | Status bit 3 |
|---|---|---|---|
| 1 | control = ctl \| 02 (data is FF) | D4 | D5 |
| 2 | data = FD | D2 | D0 |
| 3 | data = FC | D1 | D7 |
| 4 | data = FE | D3 | D6 |
| 5 | control = ctl, then data = FF; settle | | |

Settle before each status read. Status bit 7 in step 1 gives the type:
- 1: a MIDI byte from the current source port
- 0: a port tag. If it is 0-8 it becomes the current source port; otherwise it is ignored

Step 5 presumably acknowledges the byte [inferred].

## Start-up [code]

1. control = 0C; wait 50 ms; pulse bit 0; wait 50 ms
2. control = 00 (reset), data = 00; wait 100 ms; pulse bit 0
3. Detect, still in reset:
   - data = 01: status & 88 must be 00
   - data = 00: status & 88 must be 80
   - control = 02: status & 80 must be 0
4. Measure settle times (below); data = FF
5. control = 0C; wait 100 ms
6. Send `F0 00 00 37 02 6E F7` to port 8
7. Set control bit 4 to enable the IRQ

Shutdown: clear bit 4, send `F0 00 00 37 02 6F F7` to port 8, wait 50 ms, reset again, data = 00.

## Interrupt handler [code]

Loop until nothing is left: while status & 08, read a byte and pass it to its input port;
then, if status & 20, send one queued byte.

## Timing

There are no fixed microsecond values. In reset, status bit 7 echoes data bit 0 and control bit 1,
so the driver binary-searches the shortest delay at which each echo is reliable, then pads it:

| Delay | Padding |
|---|---|
| data rising and data falling | both = 2 x (rising + falling) + 1 |
| control bit 1 being set | 2.5 x measured + 2 |
| control bit 1 being cleared | 2 x measured + 3 |

Units are CPU loop counts. New hardware should measure the same way or start with generous delays.
Eight full MIDI streams in one direction need about 25,000 bytes/s, or 40 us per byte.

## Commands

[COMMANDS.md](COMMANDS.md) summarises the documented commands. The original list is `SYSEX.TXT`, inside `Setup.EXE`.
Send commands to port 8; replies arrive on port 8. These are not in that file:

| Message | Meaning |
|---|---|
| `F0 00 00 37 02 6E F7` | Sent at start-up |
| `F0 00 00 37 02 6F F7` | Sent at shutdown |
| `F0 00 00 37 02 68 00 00 xx F7` | Sent by 8FIXPORT. Bit 0 = Micro Channel type port, bit 1 = inverted IRQ. The readme says the interface retains it |

First test: `F0 00 00 37 02 14 00 F7` (RAM test) should return `F0 00 00 37 02 1F 00 14 07 0F F7`.
8PSEDIAG uses this command as its connection check. It is safer than 68, which changes stored settings.

## Possible driver bug

The Windows "Broadcast" output is device 9. The VxD reduces the device number modulo 9, giving wire
port 0 (MIDI OUT 1 only) instead of FF. This is from reading the code only.

## How this was checked

The original VxD routines were run in a small emulator and `mq8pse.c` was run against the same simulated
interface. Every register access and delay matched: start-up, detection failure, shutdown, 6000 random
sends, a send timeout, and all 256 byte values on all 9 receive ports. The settle-time measurement
also matched, for 42 simulated line speeds. It is used when the `delay` callback is set; otherwise
`settle` is called instead.

The simulated interface was built from this analysis, so this proves the C code behaves like the driver.
That alone does not prove how real hardware responds, but the same code has since worked with a real
8Port/SE; see [BRIDGE.md](BRIDGE.md).
