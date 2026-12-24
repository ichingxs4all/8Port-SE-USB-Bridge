# 8Port/SE commands

A short summary, in our own words, of the sysex commands the 8Port/SE understands. Music Quest's full
description is `SYSEX.TXT`, inside the original Windows installer; it is not included here.

Send commands to the bridge's **Control** port. Replies arrive on **Sync**. Every message starts with
`F0 00 00 37 02` and ends with `F7`; the table shows only what goes between. Numbers are hexadecimal.

"Tested" means used on a real unit during this project.

| Bytes | Does | Reply | Tested |
|---|---|---|---|
| `14 00` | RAM test | `1F 00 14 07 0F` good, `1F 00 14 00 00` bad | yes |
| `15 00` | ROM checksum | `1F 00 15 0x 0y` | yes |
| `16 00` | ROM revision | `1F 00 16 0x 0y` | yes |
| `66` | Read current program number | `67 pp` | yes |
| `60 pp` | Load program | `64 60`, can take seconds | no |
| `62 pp` | **Store** the active program (user programs only) | `64 62`, can take seconds | no |
| `65 pp` | Change the program number only | `64 65` | no |
| `58 ss dd` | Read the routing from ss to dd | `59 ss dd aa m1 m2 c1 c2 c3 c4` | yes |
| `57 ss dd aa m1 m2 c1 c2 c3 c4` | Set the routing from ss to dd | `64 57` | yes |
| `20 00 7E 01` | SMPTE sync mode (default) | - | no |
| `20 00 7E 02` | SMPTE stripe mode | - | no |
| `70 00 fm hr mn sc fr` | Start the SMPTE generator, time in BCD (stripe mode) | - | no |
| `71 00 fm hr mn sc fr` | The same, time in binary | - | no |
| `76 00` | Stop the generator, output leader tone | - | no |

Programs `pp`: 00-07 are user programs 1-8, 08-0F are factory programs 1-8.
SMPTE formats `fm`: 00 = 24, 02 = 25, 04 = 29.97 drop, 06 = 30 non-drop, 16 = 29.97 non-drop.

## Routing

`ss` and `dd` are 00 for the computer and 01-08 for MIDI ports 1-8. Changes apply to the active program at
once and are lost unless stored with `62`. `aa` is added to the channel number (00 = no change).

| Bit | `m1` passes | `m2` passes |
|---|---|---|
| 6 | notes | MIDI time code |
| 5 | poly pressure | system common |
| 4 | controllers | clock, start, stop, continue |
| 3 | program change | active sensing, reset |
| 2 | channel pressure | - |
| 1 | pitch bend | - |
| 0 | sysex | - |

Channels are four groups of four bits: `c1` = 13-16, `c2` = 9-12, `c3` = 5-8, `c4` = 1-4, lowest channel in bit 0.
Everything on: `aa m1 m2 c1 c2 c3 c4` = `00 7F 78 0F 0F 0F 0F`.

To switch a route off, send zeros for all seven. The unit clears the unused fields itself, so a route
switched off with only `m1` and `m2` at zero also reads back as all zeros.

There are also commands for SMPTE settings and user bits, and for the footswitch and trigger input.
They are not covered here.
