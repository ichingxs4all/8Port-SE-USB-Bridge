/* USB-MIDI 1.0 descriptors: 10 outputs and 9 inputs, each with a name. */
#ifndef USBDESC_H
#define USBDESC_H
#include "bridge.h"

#define STR_OUT 0x10    /* string index of output cable 0 */
#define STR_IN  0x20    /* string index of input cable 0  */
#define MS_LEN  (7 + 15 * (N_OUT + N_IN) + 9 + 4 + N_OUT + 9 + 4 + N_IN)

static inline void usb_midi_desc(void (*put)(const uint8_t *, uint8_t),
                                 uint8_t ifc, uint8_t ep_out, uint8_t ep_in)
{
#define D(...) do { const uint8_t d_[] = { __VA_ARGS__ }; put(d_, sizeof d_); } while (0)
    uint8_t c;
    D(8, 0x0B, ifc, 2, 1, 1, 0, 0);                       /* interface association */
    D(9, 4, ifc, 0, 0, 1, 1, 0, 0);                       /* audio control         */
    D(9, 0x24, 1, 0, 1, 9, 0, 1, (uint8_t)(ifc + 1));
    D(9, 4, (uint8_t)(ifc + 1), 0, 2, 1, 3, 0, 0);        /* MIDI streaming        */
    D(7, 0x24, 1, 0, 1, MS_LEN & 0xFF, MS_LEN >> 8);
    for (c = 0; c < N_OUT; c++) {                         /* computer -> 8Port/SE  */
        D(6, 0x24, 2, 1, (uint8_t)(0x01 + c), (uint8_t)(STR_OUT + c));
        D(9, 0x24, 3, 2, (uint8_t)(0x21 + c), 1, (uint8_t)(0x01 + c), 1, (uint8_t)(STR_OUT + c));
    }
    for (c = 0; c < N_IN; c++) {                          /* 8Port/SE -> computer  */
        D(6, 0x24, 2, 2, (uint8_t)(0x41 + c), (uint8_t)(STR_IN + c));
        D(9, 0x24, 3, 1, (uint8_t)(0x61 + c), 1, (uint8_t)(0x41 + c), 1, (uint8_t)(STR_IN + c));
    }
    D(9, 5, ep_out, 2, 64, 0, 0, 0, 0);
    D(4 + N_OUT, 0x25, 1, N_OUT);
    for (c = 0; c < N_OUT; c++) D((uint8_t)(0x01 + c));
    D(9, 5, (uint8_t)(0x80 | ep_in), 2, 64, 0, 0, 0, 0);
    D(4 + N_IN, 0x25, 1, N_IN);
    for (c = 0; c < N_IN; c++) D((uint8_t)(0x61 + c));
#undef D
}

/* Name for a string index, or 0. buf needs 20 bytes. */
static inline const char *usb_midi_name(uint8_t idx, char *buf)
{
    const char *s = 0; uint8_t n = 0, i = 0;
    if (idx == 2) return "8Port-SE Bridge";               /* product name */
    if (idx >= STR_OUT && idx < STR_OUT + N_OUT) {
        n = idx - STR_OUT; s = n == 8 ? "Control" : n == 9 ? "Broadcast" : "Out ";
    } else if (idx >= STR_IN && idx < STR_IN + N_IN) {
        n = idx - STR_IN;  s = n == 8 ? "Sync" : "In ";
    }
    if (!s) return 0;
    while (s[i]) { buf[i] = s[i]; i++; }
    if (n < 8) buf[i++] = (char)('1' + n);
    buf[i] = 0;
    return buf;
}
#endif
