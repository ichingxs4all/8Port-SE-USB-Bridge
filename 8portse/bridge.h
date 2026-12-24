/* USB-MIDI <-> 8Port/SE bridge logic. No hardware access, so it can be tested on a PC. */
#ifndef BRIDGE_H
#define BRIDGE_H
#include "mq8pse.h"
#ifdef __cplusplus
extern "C" {
#endif
#define N_OUT 10   /* cables 0-7 = MIDI OUT 1-8, 8 = Control, 9 = Broadcast */
#define N_IN   9   /* cables 0-7 = MIDI IN 1-8,  8 = Sync                   */
#define EVQ   32   /* USB events waiting to go to the host (power of 2)     */

typedef struct { uint8_t status, n, buf[3], sysex; } midi_parser;

typedef struct {
    mq8 *m;
    int      (*usb_read)(uint8_t ev[4]);          /* 1 = got an event             */
    int      (*usb_write)(const uint8_t ev[4]);   /* 1 = sent, 0 = busy, -1 = no host */
    uint32_t (*now_ms)(void);
    void     (*on_sync)(uint8_t byte);            /* optional: watch sync port    */
    uint8_t online, tx_n, tx_i, tx_port, tx[3];
    uint8_t q_head, q_tail, q[EVQ][4];
    uint32_t t_ready, t_retry;
    midi_parser p[N_IN];
} bridge;

void bridge_init(bridge *b);       /* set the callbacks first */
void bridge_poll(bridge *b);       /* call continuously       */
int  bridge_ram_test(bridge *b);   /* send the RAM test; reply arrives on Sync */
#ifdef __cplusplus
}
#endif
#endif
